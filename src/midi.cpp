#include "backend.h"

#include <QByteArrayView>
#include <QFileInfo>
#include <QUrl>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <deque>

namespace {
struct Reader {
    QByteArrayView bytes;

    QByteArrayView take(qsizetype size) {
        if (size < 0 || size > bytes.size()) return {};
        const auto part = bytes.first(size);
        bytes = bytes.sliced(size);
        return part;
    }

    int byte() {
        return bytes.empty() ? -1 : quint8(take(1).front());
    }

    int variable() {
        int value = 0;
        for (int i = 0; i < 4; ++i) {
            const int data = byte();
            if (data < 0) return -1;
            value = (value << 7) | (data & 0x7f);
            if (!(data & 0x80)) return value;
        }
        return -1;
    }
};

struct Note {
    int pitch;
    qint64 start, end;
};

struct Tempo {
    qint64 tick;
    int micros;
    double seconds = 0;
};

bool readTrack(Reader track, QList<Note> &notes, QList<Tempo> &tempos) {
    QHash<int, std::deque<qint64>> active;
    qint64 tick = 0;
    int running = 0;
    while (!track.bytes.empty()) {
        const int delta = track.variable();
        if (delta < 0 || track.bytes.empty()) return false;
        tick += delta;
        int status = quint8(track.bytes.front());
        if (status >= 0x80) {
            track.byte();
            running = status < 0xf0 ? status : 0;
        } else {
            status = running;
            if (!status) return false;
        }

        if (status >= 0xf0) {
            if (status != 0xff && status != 0xf0 && status != 0xf7) return false;
            const int type = status == 0xff ? track.byte() : -1;
            const int length = track.variable();
            if (length < 0 || length > track.bytes.size()) return false;
            const auto payload = track.take(length);
            if (type == 0x2f) return length == 0;
            if (type == 0x51 && length == 3) {
                const int micros = (quint8(payload[0]) << 16) | (quint8(payload[1]) << 8) | quint8(payload[2]);
                if (!micros) return false;
                tempos.append({tick, micros});
            }
            continue;
        }

        const int kind = status & 0xf0;
        const int pitch = track.byte();
        const int value = kind == 0xc0 || kind == 0xd0 ? 0 : track.byte();
        if (pitch < 0 || pitch >= 128 || value < 0 || value >= 128) return false;
        if ((status & 0xf) == 9 || pitch < 21 || pitch > 108) continue; // GM percussion and keys outside the piano.
        if (kind != 0x80 && kind != 0x90) continue;

        const int key = (status & 0xf) * 128 + pitch;
        if (kind == 0x90 && value > 0) {
            active[key].push_back(tick);
        } else if (auto it = active.find(key); it != active.end()) {
            const auto start = it->front();
            if (tick > start) {
                if (notes.size() >= 100000) return false;
                notes.append({pitch, start, tick});
            }
            it->pop_front();
            if (it->empty()) active.erase(it);
        }
    }
    return false; // A complete track ends with an end-of-track event.
}

QVariantMap parseMidi(QByteArrayView bytes) {
    Reader file{bytes};
    if (file.take(4) != "MThd") return {};
    const auto headerSize = file.take(4);
    if (headerSize.size() != 4) return {};
    const auto header = file.take(qFromBigEndian<quint32>(headerSize.data()));
    if (header.size() < 6) return {};
    const auto format = qFromBigEndian<quint16>(header.data());
    const auto tracks = qFromBigEndian<quint16>(header.data() + 2);
    const auto division = qFromBigEndian<quint16>(header.data() + 4);
    if (format > 1 || !tracks || (format == 0 && tracks != 1) || !division || (division & 0x8000))
        return {};

    QList<Note> notes;
    QList<Tempo> tempos{{0, 500000}};
    for (int track = 0; track < tracks;) {
        const auto type = file.take(4);
        const auto size = file.take(4);
        if (size.size() != 4) return {};
        const auto length = qFromBigEndian<quint32>(size.data());
        const auto data = file.take(length);
        if (data.size() != length) return {};
        if (type != "MTrk") continue;
        if (!readTrack({data}, notes, tempos)) return {};
        ++track;
    }
    if (notes.empty()) return {};

    std::stable_sort(tempos.begin(), tempos.end(), [](const Tempo &a, const Tempo &b) { return a.tick < b.tick; });
    for (qsizetype i = 1; i < tempos.size(); ++i) {
        const auto &previous = tempos[i - 1];
        tempos[i].seconds = previous.seconds + double(tempos[i].tick - previous.tick) * previous.micros / (division * 1e6);
    }
    const auto tempoAt = [&tempos](qint64 tick) -> const Tempo & {
        return *std::prev(std::upper_bound(tempos.cbegin(), tempos.cend(), tick,
                                          [](qint64 at, const Tempo &tempo) { return at < tempo.tick; }));
    };
    const auto secondsAt = [&](qint64 tick) {
        const auto &tempo = tempoAt(tick);
        return tempo.seconds + double(tick - tempo.tick) * tempo.micros / (division * 1e6);
    };

    std::sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) { return a.start < b.start; });
    const int bpm = std::clamp(int(std::lround(60e6 / tempoAt(notes.front().start).micros)), 30, 240);
    // Overlapping parts may share a key. Merge exact unisons and end a held key
    // at its next attack so each lesson event can be played on one piano.
    QList<Note> playable;
    std::array<qsizetype, 128> last;
    last.fill(-1);
    for (const auto &note : notes) {
        auto &index = last[note.pitch];
        if (index >= 0) {
            auto &previous = playable[index];
            if (previous.start == note.start) {
                previous.end = std::max(previous.end, note.end);
                continue;
            }
            previous.end = std::min(previous.end, note.start);
        }
        index = playable.size();
        playable.append(note);
    }

    QVariantList result;
    result.reserve(playable.size());
    const double origin = secondsAt(playable.front().start);
    for (const auto &note : playable) {
        const double start = secondsAt(note.start);
        result.append(QVariantMap{{"note", note.pitch}, {"start", (start - origin) * bpm / 60},
                                  {"length", (secondsAt(note.end) - start) * bpm / 60}});
    }
    return {{"notes", result}, {"bpm", bpm}};
}
} // namespace

QVariantMap Backend::loadMidi(const QUrl &url) const {
    if (!url.isLocalFile()) return {};
    const QFileInfo info(url.toLocalFile());
    const auto extension = info.suffix().toLower();
    if (!info.isFile() || (extension != "mid" && extension != "midi")) return {};

    constexpr qint64 maxSize = 8 * 1024 * 1024;
    QFile input(info.filePath());
    if (!input.open(QIODevice::ReadOnly) || input.size() > maxSize) return {};
    const auto bytes = input.read(maxSize + 1);
    if (bytes.size() > maxSize) return {};
    auto song = parseMidi(bytes);
    if (!song.isEmpty()) song.insert("title", info.completeBaseName());
    return song;
}
