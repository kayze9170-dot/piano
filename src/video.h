#pragma once
#include <QList>
#include <QString>

struct PianoState {
    unsigned sample;
    int base;
    QList<int> keys;
    bool pedal;
};

bool encodeVideo(const QString &wav, const QString &target, const QList<PianoState> &states,
                 unsigned samples);
