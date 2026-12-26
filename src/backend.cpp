#include "backend.h"
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QStandardPaths>
#include <QtConcurrentRun>
#include <cmath>

Backend::Backend(const QString &recordingDirectory) : recordingDirectory(recordingDirectory) {
    for (int i = 0; i < 30; ++i) {
        int midi = 21 + 3 * i;
        QString name = QStringList{"C", "Ds", "Fs", "A"}[(midi % 12) / 3] + QString::number(midi / 12 - 1);
        QFile f(":/keys/" + name + ".pcm");
        if (!f.open(QIODevice::ReadOnly))
            qFatal("Missing piano sample");
        auto &s = samples[i];
        s.data = f.readAll();
        const auto *p = reinterpret_cast<const qint16 *>(s.data.constData());
        int peak = 1;
        for (int j = 0; j < s.data.size() / 2; ++j)
            peak = std::max(peak, std::abs(int(p[j])));
        s.gain = 0.44 / std::sqrt(peak * 6000.);
    }
    qApp->installEventFilter(this);
    connect(this, &Backend::changed, this, &Backend::snapshot);
    connect(&encoder, &QFutureWatcher<bool>::finished, this, [this] {
        busy = false;
        encodeError = !encoder.result();
        if (!encodeError)
            path = movie;
        emit changed();
    });
    connect(&flush, &QTimer::timeout, this, &Backend::drain);
}
Backend::~Backend() {
    sink.reset();
    if (recording())
        finish();
    encoder.waitForFinished();
}
void Backend::startAudio() {
    QAudioFormat fmt;
    fmt.setSampleRate(48000);
    fmt.setChannelConfig(QAudioFormat::ChannelConfigStereo);
    fmt.setSampleFormat(QAudioFormat::Float);
    sink = std::make_unique<QAudioSink>(fmt);
    sink->setBufferFrameCount(256);
    connect(sink.get(), &QAudioSink::stateChanged, this, [this](QtAudio::State state) {
        if (state == QtAudio::StoppedState && sink && sink->error() != QtAudio::NoError) {
            unavailable = true;
            emit changed();
        }
    });
    sink->start([this](QSpan<float> block) { renderStereo(block); });
    unavailable = sink->error() != QtAudio::NoError;
}

void Backend::renderStereo(QSpan<float> out) {
    // Expand backwards in place so the audio callback needs no extra buffer.
    const qsizetype frames = out.size() / 2;
    render(out.first(frames));
    for (qsizetype i = frames; i > 0; --i) {
        const float sample = out[i - 1];
        out[2 * i - 2] = sample;
        out[2 * i - 1] = sample;
    }
}

void Backend::setInstrument(int value) {
    if (value < Grand || value > Bell || value == instrument())
        return;
    selected = static_cast<Instrument>(value);
    emit instrumentChanged();
}

// Electric voices use phase in radians instead of a PCM read position.
double Backend::Voice::electricSample() {
    attack += (1 - attack) * 0.018;
    double signal = std::sin(pos);
    if (tone == Electric) {
        signal += overtone * (0.36 * std::sin(2 * pos) + 0.18 * std::sin(3 * pos));
        signal *= 0.88 + 0.12 * std::cos(pos / step * 0.00062);
        overtone *= 0.99994;
    } else {
        signal += overtone * (0.32 * std::sin(2.007 * pos) + 0.55 * std::sin(3.51 * pos));
        overtone *= 0.99997;
    }
    pos += step;
    gain *= decay;
    return signal * attack * gain;
}

// Each attack has a distinct id so rapid repeats can overlap the previous release.
void Backend::render(QSpan<float> out) {
    std::fill(out.begin(), out.end(), 0.f);
    for (int k = 0; k < 88; ++k) {
        unsigned id = gates[k].load();
        if (!(id & 0x7fffffffU) || seen[k] == (id & 0x7fffffffU))
            continue;
        id &= 0x7fffffffU;
        seen[k] = id;
        auto v = std::min_element(voices.begin(), voices.end(), [](auto &a, auto &b) {
            return (a.key < 0 ? 0 : a.id) < (b.key < 0 ? 0 : b.id);
        });
        int n = (k + 1) / 3;
        *v = {k, 0, (32000. / 48000) * std::exp2((k - 3 * n) / 12.), samples[n].gain, id, false, selected.load()};
        const double frequency = 27.5 * std::exp2(k / 12.);
        constexpr double radians = 6.283185307179586 / 48000;
        if (v->tone == Electric || v->tone == Bell) {
            v->step = radians * frequency;
            v->gain = 0.23;
            v->decay = std::exp(-(0.85 + frequency / 900) / 48000);
        } else if (v->tone != Grand) {
            const double cutoff = v->tone == Felt ? 350 + frequency * 1.1 : 1400 + frequency;
            v->filter = 1 - std::exp(-radians * cutoff);
        }
    }
    for (auto &v : voices) {
        if (v.key < 0)
            continue;
        const unsigned gate = gates[v.key].load();
        if (!gate || (!held && gate != v.id))
            v.damping = true;
        if (v.tone == Electric || v.tone == Bell) {
            for (float &x : out) {
                x += v.electricSample();
                if (v.damping)
                    v.gain *= 0.99955;
                if (v.gain < 0.00001) {
                    v.key = -1;
                    break;
                }
            }
            continue;
        }
        const auto &data = samples[(v.key + 1) / 3].data;
        const auto *p = reinterpret_cast<const qint16 *>(data.constData());
        for (float &x : out) {
            int i = int(v.pos);
            if (i + 1 >= data.size() / 2 || v.gain < 1e-8) {
                v.key = -1;
                break;
            }
            double sample = (p[i] + (p[i + 1] - p[i]) * (v.pos - i)) * v.gain;
            if (v.tone != Grand) {
                v.low += v.filter * (sample - v.low);
                sample = v.tone == Felt ? v.low * 1.12 : sample + 0.85 * (sample - v.low);
            }
            x += sample;
            v.pos += v.step;
            if (v.damping)
                v.gain *= 0.99955;
        }
    }
    const int speed = bpm.load();
    const float gain = volume.load();
    if (!speed)
        tick = beat = 0;
    for (float &x : out) {
        if (speed) {
            if (tick < 1800)
                x += 0.25 * std::sin(tick * (beat ? 0.14 : 0.21)) * std::exp(-tick / 320.);
            if (++tick >= 2880000 / speed) {
                tick = 0;
                beat = (beat + 1) % 4;
            }
        }
        x = std::tanh(x * gain);
    }
    // Only the GUI thread touches the file. Never block the audio callback on disk I/O.
    const unsigned session = capturing.load();
    if (session) {
        unsigned h = head.load();
        if (h - tail.load() + unsigned(out.size()) > ring.size()) {
            overflow = true;
            return;
        }
        for (float x : out)
            ring[h++ % ring.size()] = qint16(x * 32767);
        if (session == capturing)
            head = h;
    }
}
QStringList Backend::notes() const {
    QStringList result;
    const auto values = down.values();
    for (int i = 21; i <= 108; ++i)
        if (values.contains(i))
            result << QString::number(i);
    return result;
}
// Use the same sample clock for the practice roll and the recording.
void Backend::beginNote(int source, int note) {
    heldNotes.insert(source, takeNotes.size());
    takeNotes.append(QVariantMap{{"note", note}, {"start", (head.load() - origin) / 48000.0}});
}
void Backend::endNote(int source) {
    if (!heldNotes.contains(source)) return;
    auto &entry = takeNotes[heldNotes.take(source)];
    auto event = entry.toMap();
    event["length"] = std::max(1.0 / 48000, (head.load() - origin) / 48000.0 - event["start"].toDouble());
    entry = event;
}
void Backend::press(int source, int note) {
    if (note < 21 || note > 108 || down.value(source) == note)
        return;
    release(source);
    down[source] = note;
    gates[note - 21] = ++serial;
    if (recording()) beginNote(source, note);
    emit changed();
    emit noteAttacked(note);
}
void Backend::release(int source) {
    endNote(source);
    int note = down.take(source);
    if (!note)
        return;
    if (!down.values().contains(note))
        gates[note - 21] |= 0x80000000U;
    emit changed();
}
void Backend::sustain(bool on, bool keyboard) {
    (keyboard ? space : latched) = on;
    held = pedal();
    emit changed();
}
void Backend::panic() {
    latched = false;
    releaseInputs();
}
void Backend::releaseInputs() {
    for (int source : heldNotes.keys()) endNote(source);
    down.clear();
    for (auto &g : gates)
        g = 0;
    space = false;
    held = latched;
    emit changed();
}
void Backend::shift(int direction) {
    first = std::clamp(first + 12 * direction, 24, 84);
    emit changed();
}
bool Backend::eventFilter(QObject *, QEvent *e) {
    if (e->type() == QEvent::ApplicationDeactivate)
        releaseInputs();
    if (e->type() != QEvent::KeyPress && e->type() != QEvent::KeyRelease)
        return false;
    auto *key = static_cast<QKeyEvent *>(e);
    bool on = e->type() == QEvent::KeyPress;
    if (on && key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return false;
    static const QString keys = "ZSXDCVGBHNJMQ2W3ER5T6Y7UI";
    static const QString ru = QStringLiteral("ЯЫЧВСМПИРТОЬЙ2Ц3УК5Е6Н7ГШ");
    int k = keys.indexOf(key->text().toUpper().left(1));
    if (key->text().isEmpty())
        k = -1;
    if (k < 0 && !key->text().isEmpty())
        k = ru.indexOf(key->text().toUpper().left(1));
    if (k < 0 && key->key() <= 127)
        k = keys.indexOf(QChar(key->key()));
    int source = key->nativeScanCode() ? int(key->nativeScanCode()) + 1000 : k + 1;
    if (!on && down.contains(source) && !key->isAutoRepeat()) {
        release(source);
        return true;
    }
    if (key->key() == Qt::Key_Space) {
        if (key->isAutoRepeat())
            return true;
        if (on && key->modifiers().testFlag(Qt::ShiftModifier))
            sustain(!latched, false);
        else if (on || space)
            sustain(on, true);
        return true;
    }
    if (k < 0)
        return false;
    if (on && !key->isAutoRepeat())
        press(source, first + k);
    return true;
}
void Backend::snapshot() {
    if (!filming())
        return;
    auto keys = down.values();
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    timeline.append({timeline.isEmpty() ? 0U : head.load() - origin, first, keys, pedal()});
}
void Backend::record() {
    if (recording() && !videoMode)
        finish();
    else if (!recording())
        begin(false);
}
void Backend::video() {
    if (filming())
        finish();
    else if (!recording())
        begin(true);
}
void Backend::begin(bool asVideo) {
    if (busy || unavailable)
        return;
    videoMode = asVideo;
    encodeError = false;
    timeline.clear();
    takeNotes.clear();
    const QString dir = recordingDirectory.isEmpty()
        ? QStandardPaths::writableLocation(asVideo ? QStandardPaths::MoviesLocation
                                                   : QStandardPaths::MusicLocation) + "/Keyfable"
        : recordingDirectory;
    path = dir + QDateTime::currentDateTime().toString("/yyyy-MM-dd_HH-mm-ss-zzz") + ".wav";
    file.setFileName(path);
    writeError =
        !QDir().mkpath(dir) || !file.open(QIODevice::WriteOnly) || file.write(QByteArray(44, 0)) != 44;
    if (writeError) {
        if (file.isOpen())
            file.cancelWriting(), file.commit();
        path.clear();
    } else {
        origin = head.load();
        tail = origin;
        overflow = false;
        for (auto it = down.cbegin(); it != down.cend(); ++it)
            beginNote(it.key(), it.value());
        capturing = ++take;
        flush.start(100);
    }
    emit changed();
}
void Backend::drain() {
    unsigned t = tail.load(), h = head.load();
    while (t != h) {
        unsigned start = t % ring.size(), n = std::min(h - t, unsigned(ring.size()) - start);
        if (file.write(reinterpret_cast<const char *>(&ring[start]), 2 * n) != 2 * n) {
            writeError = true;
            break;
        }
        t += n;
    }
    tail = t;
    if (overflow)
        writeError = true;
    if (capturing && (writeError || file.pos() > 4000000000LL))
        finish();
}
void Backend::finish() {
    capturing = false;
    for (int source : heldNotes.keys()) endNote(source);
    flush.stop();
    drain();
    quint32 bytes = file.pos() - 44;
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    if (!file.seek(0))
        writeError = true;
    stream.writeRawData("RIFF", 4);
    stream << quint32(bytes + 36);
    stream.writeRawData("WAVEfmt ", 8);
    stream << quint32(16) << quint16(1) << quint16(1) << quint32(48000) << quint32(96000) << quint16(2)
           << quint16(16);
    stream.writeRawData("data", 4);
    stream << bytes;
    if (!file.commit())
        writeError = true;
    if (!writeError && !takeNotes.isEmpty()) {
        previousNotes = std::move(takeNotes);
        emit takeChanged();
    }
    if (videoMode && !writeError) {
        movie = path.chopped(4) + ".mp4";
        busy = true;
        encoder.setFuture(
            QtConcurrent::run([wav = path, target = movie, states = std::move(timeline), bytes] {
                if (!encodeVideo(wav, target, states, bytes / 2))
                    return false;
                QFile::remove(wav);
                return true;
            }));
    }
    emit changed();
}
