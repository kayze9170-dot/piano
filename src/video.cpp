#include "video.h"
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QPainter>
#include <QProcess>
#include <QTemporaryFile>
#include <cmath>

namespace {
constexpr int frameSamples = 48000 / 30;
constexpr int rail = 414;
constexpr int trailSamples = 96000;

bool black(int note) { return (0x54a >> (note % 12)) & 1; }

QRectF keyRect(int midi, int base) {
    constexpr int positions[] = {0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6};
    const bool low = base == 24;
    const double unit = 1200. / (low ? 17 : 15);
    const int slot = (midi / 12 - base / 12) * 7 + positions[midi % 12] + (low ? 2 : 0);
    const bool dark = black(midi);
    return {41 + (slot - (dark ? 0.31 : 0.)) * unit, rail, unit * (dark ? 0.62 : 1.) - 2, dark ? 155. : 262.};
}

QString pitch(int midi) {
    static const QStringList names{"C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"};
    return names[midi % 12] + QString::number(midi / 12 - 1);
}

void draw(QImage &image, const QList<PianoState> &states, int start, int current, int now) {
    const auto &state = states[current];
    const int first = state.base == 24 ? 21 : state.base;
    const int last = state.base + 24;
    const QColor mint("#80dfbd"), blue("#83baff"), ink("#11181d");
    image.fill(ink);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    QFont font;
    font.setPixelSize(28);
    font.setBold(true);
    p.setFont(font);
    p.setPen(Qt::white);
    p.drawText(40, 62, "Keyfable");
    QStringList chord;
    for (int key : state.keys)
        chord << pitch(key);
    p.setPen(mint);
    p.drawText(QRect(200, 20, 880, 62), Qt::AlignCenter, chord.join("   "));
    font.setPixelSize(18);
    p.setFont(font);
    p.setPen(state.pedal ? mint : QColor("#83949d"));
    p.drawText(QRect(1080, 20, 160, 62), Qt::AlignRight | Qt::AlignVCenter, "SUSTAIN");
    p.fillRect(40, 100, 1200, rail - 100, QColor("#182228"));
    for (int n = first; n <= last; ++n) {
        if (black(n))
            continue;
        p.fillRect(QRectF(keyRect(n, state.base).x() - 1, 100, 1, rail - 100), QColor("#28353c"));
    }
    // Draw the last two seconds from the same sample clock used for the soundtrack.
    p.save();
    p.setClipRect(40, 100, 1200, rail - 100);
    p.setPen(Qt::NoPen);
    for (int i = start; i <= current; ++i) {
        int t0 = states[i].sample, t1 = i == current ? now : int(states[i + 1].sample);
        double y = rail - (now - t0) * 314. / trailSamples;
        for (int note : states[i].keys) {
            if (note < first || note > last)
                continue;
            auto r = keyRect(note, state.base);
            p.fillRect(QRectF(r.center().x() - r.width() * 0.32, y, r.width() * 0.64,
                              std::max(3., (t1 - t0) * 314. / trailSamples + 1)),
                       black(note) ? blue : mint);
        }
    }
    p.restore();
    p.setPen(Qt::NoPen);
    for (bool dark : {false, true}) {
        for (int n = first; n <= last; ++n) {
            if (black(n) != dark)
                continue;
            const auto rect = keyRect(n, state.base);
            const bool active = state.keys.contains(n);
            p.setBrush(active ? (dark ? blue : mint) : QColor(dark ? "#20242b" : "#f5f4ef"));
            p.drawRoundedRect(rect, 4, 4);
            if (!dark) {
                p.setPen(ink);
                p.drawText(rect.adjusted(0, 0, 0, -18), Qt::AlignHCenter | Qt::AlignBottom, pitch(n));
                p.setPen(Qt::NoPen);
            }
        }
    }
    p.fillRect(40, rail - 3, 1200, 3, mint);
}
} // namespace

bool encodeVideo(const QString &wav, const QString &target, const QList<PianoState> &states,
                 unsigned samples) {
    if (!samples || states.isEmpty())
        return false;
    QTemporaryFile temp(target + ".XXXXXX");
    if (!temp.open())
        return false;
    temp.close();
    QProcess ffmpeg;
#ifdef Q_OS_WIN
    const QString encoder = QCoreApplication::applicationDirPath() + "/tools/ffmpeg.exe";
#else
    const QString encoder = "ffmpeg";
#endif
    ffmpeg.start(encoder,
                 {"-v",      "error",       "-y",         "-f",         "rawvideo", "-pixel_format",
                  "bgra",    "-video_size", "1280x720",   "-framerate", "30",       "-i",
                  "pipe:0",  "-i",          wav,          "-c:v",       "libx264",  "-threads",
                  "4",       "-preset",     "veryfast",   "-crf",       "18",       "-pix_fmt",
                  "yuv420p", "-c:a",        "aac",        "-ac",        "2",        "-b:a",
                  "192k",    "-movflags",   "+faststart", "-f",         "mp4",      temp.fileName()});
    if (!ffmpeg.waitForStarted())
        return false;
    QImage image(1280, 720, QImage::Format_RGB32);
    int start = 0, current = 0;
    for (unsigned now = 0; now < samples; now += frameSamples) {
        while (current + 1 < states.size() && states[current + 1].sample <= now)
            ++current;
        while (start < current && states[start + 1].sample + trailSamples < now)
            ++start;
        draw(image, states, start, current, now);
        if (ffmpeg.write(reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes()) !=
            image.sizeInBytes())
            return false;
        while (ffmpeg.bytesToWrite() > image.sizeInBytes() && ffmpeg.state() == QProcess::Running)
            if (!ffmpeg.waitForBytesWritten())
                return false;
        if (ffmpeg.state() != QProcess::Running)
            return false;
    }
    ffmpeg.closeWriteChannel();
    if (!ffmpeg.waitForFinished(-1) || ffmpeg.exitStatus() != QProcess::NormalExit ||
        ffmpeg.exitCode() != 0) {
        qWarning() << ffmpeg.readAllStandardError();
        return false;
    }
    if (!temp.rename(target))
        return false;
    temp.setAutoRemove(false);
    return true;
}
