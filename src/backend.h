#pragma once
#include <QVariant>
#include "video.h"
#include <QAudioSink>
#include <QFutureWatcher>
#include <QHash>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>
#include <array>
#include <atomic>
#include <memory>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(int instrument READ instrument WRITE setInstrument NOTIFY instrumentChanged)
    Q_PROPERTY(QStringList notes READ notes NOTIFY changed)
    Q_PROPERTY(QVariantList lastTake READ lastTake NOTIFY takeChanged)
    Q_PROPERTY(bool pedal READ pedal NOTIFY changed)
    Q_PROPERTY(int base READ base NOTIFY changed)
    Q_PROPERTY(bool recording READ recording NOTIFY changed)
    Q_PROPERTY(bool filming READ filming NOTIFY changed)
    Q_PROPERTY(bool exporting READ exporting NOTIFY changed)
    Q_PROPERTY(bool videoError READ videoError NOTIFY changed)
    Q_PROPERTY(QString saved READ saved NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
    Q_PROPERTY(bool audioError READ audioError NOTIFY changed)
  public:
    explicit Backend(const QString &recordingDirectory = {});
    ~Backend() override;
    enum Instrument { Grand, Felt, Bright, Electric, Bell };
    int instrument() const { return selected.load(); }
    void setInstrument(int value);
    void startAudio();
    void render(QSpan<float> out);
    void renderStereo(QSpan<float> out);
    QStringList notes() const;
    QVariantList lastTake() const { return previousNotes; }
    bool pedal() const { return latched || space; }
    int base() const { return first; }
    bool recording() const { return file.isOpen(); }
    bool filming() const { return videoMode && recording(); }
    bool exporting() const { return busy; }
    bool videoError() const { return encodeError; }
    QString saved() const { return path; }
    bool failed() const { return writeError; }
    bool audioError() const { return unavailable; }
    Q_INVOKABLE void press(int source, int note);
    Q_INVOKABLE void release(int source);
    Q_INVOKABLE void shift(int direction);
    Q_INVOKABLE void sustain(bool on, bool keyboard);
    Q_INVOKABLE void releaseInputs();
    Q_INVOKABLE void panic();
    Q_INVOKABLE void level(double value) { volume = value; }
    Q_INVOKABLE void tempo(int value) { bpm = value; }
    Q_INVOKABLE void record();
    Q_INVOKABLE void video();
    Q_INVOKABLE QVariantMap loadMidi(const QUrl &url) const;
    bool eventFilter(QObject *, QEvent *) override;
  signals:
    void instrumentChanged();
    void changed();
    void takeChanged();
    void noteAttacked(int note);

  private:
    struct Sample {
        QByteArray data;
        double gain;
    };
    struct Voice {
        int key = -1;
        double pos = 0, step = 0, gain = 0;
        unsigned id = 0;
        bool damping = false;
        Instrument tone = Grand;
        double low = 0, filter = 0;
        double decay = 1, overtone = 1, attack = 0;
        double electricSample();
    };
    std::array<Sample, 30> samples;
    std::array<Voice, 64> voices;
    std::array<std::atomic<unsigned>, 88> gates{};
    std::array<unsigned, 88> seen{};
    std::atomic<Instrument> selected{Grand};
    std::atomic<float> volume{0.8f};
    std::atomic<int> bpm{0};
    std::atomic<bool> held{false};
    int tick = 0, beat = 0, first = 48;
    unsigned serial = 0;
    QHash<int, int> down;
    bool latched = false, space = false, unavailable = false;
    bool videoMode = false, busy = false, encodeError = false;
    unsigned origin = 0;
    QList<PianoState> timeline;
    QFutureWatcher<bool> encoder;
    QString movie;
    void begin(bool asVideo);
    void snapshot();
    QVariantList takeNotes, previousNotes;
    QHash<int, int> heldNotes;
    void beginNote(int source, int note);
    void endNote(int source);
    QSaveFile file;
    const QString recordingDirectory;
    QString path;
    bool writeError = false;
    QTimer flush;
    std::array<qint16, 48000 * 4> ring;
    std::atomic<unsigned> head{0}, tail{0};
    unsigned take = 0;
    std::atomic<unsigned> capturing{0};
    std::atomic<bool> overflow{false};
    void drain();
    void finish();
    std::unique_ptr<QAudioSink> sink;
};
