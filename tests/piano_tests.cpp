#include <QDir>
#include <QProcess>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

#ifndef Q_OS_WIN
int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}
#endif

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

#ifndef Q_OS_WIN
// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}
#endif

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class PianoTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void pianoAudio() {
        Backend b;
        std::array<float,4096> out{};
        for(int n=21;n<=108;++n) {
            b.press(1,n);
            b.render(out);
            QVERIFY(*std::max_element(out.begin(),out.end())>0.001f);
            b.release(1);
            for(int j=0;j<6;++j) b.render(out);
            QCOMPARE(*std::max_element(out.begin(),out.end()),0.f);
        }
        b.press(1,60);
        b.release(1);
        b.render(out);
        QVERIFY(*std::max_element(out.begin(),out.end())>0.001f);
        b.sustain(true,true);
        b.press(2,64);
        b.render(out);
        b.release(2);
        for(int i=0;i<8;++i) b.render(out);
        QVERIFY(*std::max_element(out.begin(),out.end())>0.001f);
        b.panic();
        QVERIFY(!b.pedal());
        QVERIFY(b.notes().isEmpty());
    }

    void pianoTones() {
        Backend piano;
        QCOMPARE(piano.instrument(), int(Backend::Grand));
        std::array<std::array<float, 4096>, 5> attacks{};
        std::array<float, 4096> tail{};
        for (int tone = Backend::Grand; tone <= Backend::Bell; ++tone) {
            piano.setInstrument(tone);
            piano.press(1, 60);
            piano.render(attacks[tone]);
            QVERIFY(*std::max_element(attacks[tone].begin(), attacks[tone].end()) > 0.001f);
            for (int other = 0; other < tone; ++other)
                QVERIFY(attacks[tone] != attacks[other]);
            piano.release(1);
            for (int i = 0; i < 8; ++i)
                piano.render(tail);
            QVERIFY(std::all_of(tail.begin(), tail.end(), [](float x) { return x == 0; }));
        }
    }

    void stereoOutput() {
        Backend piano;
        piano.press(1, 60);
        std::array<float, 8192> out{};
        piano.renderStereo(out);
        QVERIFY(*std::max_element(out.begin(), out.end()) > 0.001f);
        for (size_t i = 0; i < out.size(); i += 2)
            QCOMPARE(out[i], out[i + 1]);
    }

    void liveAudio() {
        if (!qEnvironmentVariableIsSet("PIANO_TEST_SOUND")) return;
        QTemporaryDir temp;
        Backend b(temp.path());
        b.startAudio();
        QVERIFY(!b.audioError());
        b.record();
        QVERIFY(b.recording());
        QTest::qWait(350);
        b.record();
        QVERIFY(!b.failed());
        QVERIFY(QFileInfo(b.saved()).size()>4800);
    }

    void videoRecording() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend piano(dir.path());
        piano.video();
        QVERIFY(piano.filming());
        piano.record();
        QVERIFY(piano.filming());
        auto wav = piano.saved();
        std::array<float, 1600> frame{};
        for (int i = 0; i < 60; ++i) {
            if (i == 3) piano.press(1, 60);
            if (i == 9) piano.press(2, 64);
            if (i == 15) piano.press(3, 67);
            if (i == 20) piano.sustain(true, true);
            if (i == 32) piano.release(1);
            if (i == 36) piano.release(2);
            if (i == 40) piano.release(3);
            if (i == 45) piano.press(4, 70);
            if (i == 53) piano.panic();
            piano.render(frame);
        }
        piano.video();
        QVERIFY(piano.exporting());
        QTRY_VERIFY_WITH_TIMEOUT(!piano.exporting(), 20000);
        QVERIFY(!piano.videoError());
        const auto events = piano.lastTake();
        QCOMPARE(events.size(), 4);
        QCOMPARE(events[0].toMap()["note"].toInt(), 60);
        QCOMPARE(events[0].toMap()["start"].toDouble(), 0.1);
        QCOMPARE(events[0].toMap()["length"].toDouble(), 29.0/30);
        QCOMPARE(events[3].toMap()["length"].toDouble(), 8.0/30);
        QVERIFY(!QFileInfo::exists(wav));
        QVERIFY(piano.saved().endsWith(".mp4"));
        QCOMPARE(piano.saved(), wav.chopped(4) + ".mp4");
        QProcess probe;
        probe.start("ffprobe", {"-v","error","-show_entries","stream=codec_name,channels,nb_frames",
                                "-of","default",piano.saved()});
        QVERIFY(probe.waitForFinished());
        const auto info = probe.readAllStandardOutput();
        QVERIFY(info.contains("codec_name=h264"));
        QVERIFY(info.contains("nb_frames=60"));
        QVERIFY(info.contains("codec_name=aac"));
        QVERIFY(info.contains("channels=2"));
        if (qEnvironmentVariableIsSet("PIANO_DEMO"))
            QVERIFY(QFile::copy(piano.saved(), qEnvironmentVariable("PIANO_DEMO")));
    }

    void wavRecording() {
        QTemporaryDir temp;
        QString path;
        {
            Backend b(temp.path());
            b.record();
            QVERIFY(b.recording());
            path=b.saved();
            b.press(1,60);
            std::array<float,4800> out{};
            b.render(out);
        }
        QVERIFY(path.endsWith(".wav"));
        QFile wav(path);
        QVERIFY(wav.open(QIODevice::ReadOnly));
        QCOMPARE(wav.size(),9644);
        QCOMPARE(wav.read(4),QByteArray("RIFF"));
        QVERIFY(wav.seek(44));
        QVERIFY(wav.readAll()!=QByteArray(9600,0));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
#ifdef Q_OS_WIN
        QSKIP("Hyprland integration is Linux-only");
#else
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
#endif
    }

    void themeReachesHyprlandOnceItListens() {
#ifdef Q_OS_WIN
        QSKIP("Hyprland integration is Linux-only");
#else
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
#endif
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
#ifdef Q_OS_WIN
        QCOMPARE(translator.language(), QLocale::system().name().section('_', 0, 0));
#else
        QCOMPARE(translator.language(), QString("en"));
#endif
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("language"), "en\n"));
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.path());

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        QTest::keyClick(window, Qt::Key_F6);
        QTest::keyClick(window, Qt::Key_Down);
        QCOMPARE(backend.instrument(), int(Backend::Felt));
        QTest::keyClick(window, Qt::Key_Left);
        QCOMPARE(backend.instrument(), int(Backend::Grand));
        QTest::keyClick(window, Qt::Key_Up);
        QCOMPARE(backend.instrument(), int(Backend::Bell));
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(backend.instrument(), int(Backend::Grand));
        QCOMPARE(backend.base(), 48);
        QTest::keyClick(window, Qt::Key_Return);

        QTest::keyClick(window, Qt::Key_Space, Qt::ShiftModifier);
        QVERIFY(backend.pedal());
        QTest::keyPress(window, Qt::Key_Z);
        QEvent deactivate(QEvent::ApplicationDeactivate);
        QCoreApplication::sendEvent(qApp, &deactivate);
        QVERIFY(backend.notes().isEmpty());
        QVERIFY(backend.pedal());
        QTest::keyRelease(window, Qt::Key_Z);
        QTest::keyClick(window, Qt::Key_Space, Qt::ShiftModifier);
        QVERIFY(!backend.pedal());

        auto *board=item(window->contentItem(),"board");
        QVERIFY(board);
        QTest::keyPress(window, Qt::Key_Q);
        QTest::keyPress(window, Qt::Key_E);
        QTest::keyPress(window, Qt::Key_T);
        QCOMPARE(backend.notes(),QStringList({"60","64","67"}));
        QTest::keyPress(window, Qt::Key_Space);
        QVERIFY(backend.pedal());
        QTest::keyRelease(window, Qt::Key_Space);
        QVERIFY(!backend.pedal());
        QTest::keyRelease(window, Qt::Key_Q);
        QTest::keyRelease(window, Qt::Key_E);
        QTest::keyRelease(window, Qt::Key_T);
        QVERIFY(backend.notes().isEmpty());
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(backend.base(),60);
        QPoint pos=board->mapToScene(QPointF(board->width()/15,20)).toPoint();
        QTest::mousePress(window,Qt::LeftButton,{},pos);
        QCOMPARE(backend.notes(),QStringList({"61"}));
        QTest::mouseRelease(window,Qt::LeftButton,{},pos);
        QVERIFY(backend.notes().isEmpty());

        auto *lesson = item(window->contentItem(), "practice");
        QVERIFY(lesson);
        auto *library = window->findChild<QObject *>("library");
        auto *list = window->findChild<QObject *>("lessonList");
        QVERIFY(library && list);
        QTest::keyClick(window, Qt::Key_F3);
        QTRY_VERIFY(library->property("opened").toBool());
        QCOMPARE(list->property("count").toInt(), 16);
        list->setProperty("currentIndex", 9);
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!library->property("visible").toBool());
        QTRY_COMPARE(lesson->property("selection").toInt(), 2);
        window->setProperty("bpm",240);
        QTRY_VERIFY(lesson->property("beat").toDouble() > 0.1);
        auto active = lesson->property("targets").value<QJSValue>();
        QCOMPARE(active.property("length").toInt(), 2);
        auto *whiteHint = item(board, "keyHint60");
        auto *blackHint = item(board, "keyHint61");
        QVERIFY(whiteHint && whiteHint->isVisible());
        QVERIFY(blackHint && blackHint->isVisible());
        QCOMPARE(whiteHint->property("text").toString(), QString("Q"));
        QCOMPARE(blackHint->property("text").toString(), QString("2"));
        auto *barHint = item(lesson, "barHint52");
        QVERIFY(barHint && barHint->isVisible());
        QCOMPARE(barHint->property("text").toString(), QString("C"));
        if (qEnvironmentVariableIsSet("PIANO_LESSON_SCREEN"))
            window->grabWindow().save(qEnvironmentVariable("PIANO_LESSON_SCREEN"));
        QTest::keyClick(window, Qt::Key_F3);
        QTRY_VERIFY(library->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Up);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(lesson->isVisible());
        QTRY_VERIFY(!library->property("visible").toBool());
        QCOMPARE(lesson->property("selection").toInt(), 1);
        QCOMPARE(backend.base(), 48);
        window->setProperty("bpm", 240);
        QTRY_VERIFY(lesson->property("beat").toDouble() > -3.0);
        QVERIFY(lesson->property("shown").value<QJSValue>().property("length").toInt() > 0);
        QTRY_VERIFY(lesson->property("passed").toInt() >= 3);
        QCOMPARE(lesson->property("hits").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(lesson->property("beat").toDouble() < -3.0);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!lesson->isVisible());
        QCOMPARE(backend.base(), 60);

        backend.record();
        QVERIFY(backend.recording());
        std::array<float, 24000> samples{};
        backend.press(1,60);
        backend.press(2,76);
        backend.render(samples);
        backend.release(1);
        backend.render(samples);
        backend.record();
        backend.panic();
        const auto take = backend.lastTake();
        QCOMPARE(take.size(),2);
        QCOMPARE(take[0].toMap()["start"],take[1].toMap()["start"]);
        QCOMPARE(take[0].toMap()["length"].toDouble(),0.5);
        QCOMPARE(take[1].toMap()["length"].toDouble(),1.0);
        QTest::keyClick(window, Qt::Key_F3);
        QTRY_VERIFY(library->property("opened").toBool());
        QCOMPARE(list->property("count").toInt(),17);
        list->setProperty("currentIndex",16);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(lesson->property("selection").toInt(),7);
        window->setProperty("bpm",240);
        QTRY_VERIFY(!library->property("visible").toBool());
        QCOMPARE(backend.base(), 60);
        QVERIFY(item(board, "keyHint60"));
        QVERIFY(item(board, "keyHint76"));
        QTRY_VERIFY(lesson->property("beat").toDouble() >= -0.12);
        QTest::keyPress(window,Qt::Key_Z);
        QTRY_VERIFY(lesson->property("done").toBool());
        QCOMPARE(lesson->property("passed").toInt(),2);
        QCOMPARE(lesson->property("hits").toInt(),1);
        QTest::keyRelease(window,Qt::Key_Z);

        auto *waitButton = item(window->contentItem(), "waitButton");
        QVERIFY(waitButton);
        const auto toggleWait = [&] {
            QTest::mouseClick(window, Qt::LeftButton, {}, waitButton->mapToScene(waitButton->boundingRect().center()).toPoint());
        };
        toggleWait();
        QTRY_VERIFY(lesson->property("waiting").toBool());
        QTest::keyClick(window, Qt::Key_X);
        QVERIFY(lesson->property("waiting").toBool());
        QTest::keyClick(window, Qt::Key_E);
        QVERIFY(lesson->property("waiting").toBool());
        QTest::keyClick(window, Qt::Key_Z);
        QTRY_VERIFY(lesson->property("done").toBool());
        QCOMPARE(lesson->property("hits").toInt(), 2);

        // The opening of Ode to Joy repeats E. Holding it cannot play the second E.
        QTest::keyClick(window, Qt::Key_F3);
        QTRY_VERIFY(library->property("opened").toBool());
        list->setProperty("currentIndex", 3);
        QTest::keyClick(window, Qt::Key_Return);
        window->setProperty("bpm", 240);
        QTRY_VERIFY(lesson->property("waiting").toBool());
        QTest::keyPress(window, Qt::Key_E);
        QTRY_COMPARE(lesson->property("passed").toInt(), 1);
        QTRY_VERIFY(lesson->property("waiting").toBool());
        QCOMPARE(lesson->property("beat").toDouble(), 1.);
        QCOMPARE(lesson->property("matched").value<QJSValue>().property("length").toInt(), 0);
        QTest::keyRelease(window, Qt::Key_E);
        QTest::keyClick(window, Qt::Key_E);
        QTRY_COMPARE(lesson->property("hits").toInt(), 2);
        toggleWait();
        QVERIFY(!lesson->property("waitMode").toBool());
        QTRY_VERIFY(lesson->property("beat").toDouble() >= -0.12);
        QTest::keyPress(window, Qt::Key_E);
        QTRY_VERIFY(lesson->property("passed").toInt() >= 2);
        QCOMPARE(lesson->property("hits").toInt(), 1);
        QTest::keyRelease(window, Qt::Key_E);
        QTest::keyClick(window,Qt::Key_Escape);
        QCOMPARE(backend.base(),60);

        // A take spanning the entire instrument keeps both ends on screen while
        // the typing keyboard moves independently.
        backend.record();
        QVERIFY(backend.recording());
        backend.press(1, 21);
        backend.press(2, 108);
        backend.render(samples);
        backend.record();
        backend.panic();
        QTest::keyClick(window, Qt::Key_F3);
        QTRY_VERIFY(library->property("opened").toBool());
        list->setProperty("currentIndex", list->property("count").toInt() - 1);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!library->property("visible").toBool());
        QCOMPARE(backend.base(), 24);
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(backend.base(), 36);
        QVERIFY(item(board, "keyHint21"));
        QVERIFY(item(board, "keyHint108"));
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(backend.base(), 60);

        QTest::keyClick(window, Qt::Key_F3);
        QTRY_VERIFY(library->property("opened").toBool());
        list->setProperty("currentIndex", 10);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!library->property("visible").toBool());
        auto *listen = item(window->contentItem(), "listenButton");
        QVERIFY(listen);
        QTest::mouseClick(window, Qt::LeftButton, {}, listen->mapToScene(listen->boundingRect().center()).toPoint());
        QVERIFY(lesson->property("listening").toBool());
        QCOMPARE(backend.notes(), QStringList({"52","59"}));
        QTest::keyClick(window, Qt::Key_F3);
        QTRY_VERIFY(library->property("opened").toBool());
        QVERIFY(backend.notes().isEmpty());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!library->property("visible").toBool());
        QTRY_COMPARE(backend.notes(), QStringList({"52","59"}));
        QTest::keyClick(window, Qt::Key_F3);
        QTRY_VERIFY(library->property("opened").toBool());
        list->setProperty("currentIndex", 12);
        QTest::keyClick(window, Qt::Key_Right);
        QTRY_VERIFY(!library->property("visible").toBool());
        QCOMPARE(lesson->property("selection").toInt(), 13);
        QTRY_COMPARE(backend.notes(), QStringList({"64"}));
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(!lesson->property("listening").toBool());
        QVERIFY(backend.notes().isEmpty());
        QCOMPARE(lesson->property("hits").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Escape);

        // Format 1 with a tempo track, a chord and running-status note-offs.
        const auto midi = QByteArray::fromHex(
            "4d546864 00000006 0001 0002 01e0"
            "4d54726b 00000013 00ff510307a120 8360ff51030f4240 00ff2f00"
            "4d54726b 00000019 00903c64 004064 83603c00 004000 004364 83604300 00ff2f00");
        const QUrl midiUrl = QUrl::fromLocalFile(dir.filePath("Tempo change.midi"));
        const QUrl midUrl = QUrl::fromLocalFile(dir.filePath("Tempo change.mid"));
        const QUrl brokenUrl = QUrl::fromLocalFile(dir.filePath("Truncated.mid"));
        QVERIFY(write(midiUrl.toLocalFile(), midi));
        QVERIFY(write(midUrl.toLocalFile(), midi));
        QVERIFY(write(brokenUrl.toLocalFile(), midi.chopped(1)));
        QCOMPARE(backend.loadMidi(midUrl), backend.loadMidi(midiUrl));
        QVERIFY(backend.loadMidi(brokenUrl).isEmpty());
        const auto song = backend.loadMidi(midiUrl);
        QCOMPARE(song.value("bpm").toInt(), 120);
        const auto imported = song.value("notes").toList();
        QCOMPARE(imported.size(), 3);
        QCOMPARE(imported[0].toMap().value("length").toDouble(), 1.);
        QCOMPARE(imported[2].toMap().value("start").toDouble(), 1.);
        QCOMPARE(imported[2].toMap().value("length").toDouble(), 2.);

        QTest::keyClick(window, Qt::Key_F3);
        QTRY_VERIFY(library->property("opened").toBool());
        auto *midiDialog = window->findChild<QObject *>("midiDialog");
        QVERIFY(midiDialog);
        QVERIFY(midiDialog->setProperty("selectedFile", midiUrl));
        QVERIFY(QMetaObject::invokeMethod(midiDialog, "accepted"));
        QCOMPARE(list->property("count").toInt(), 18);
        QCOMPARE(list->property("currentIndex").toInt(), 17);
        QVERIFY(midiDialog->setProperty("selectedFile", brokenUrl));
        QVERIFY(QMetaObject::invokeMethod(midiDialog, "accepted"));
        QVERIFY(library->property("midiError").toBool());
        QCOMPARE(list->property("count").toInt(), 18);
        QTest::keyClick(window, Qt::Key_Right);
        QTRY_VERIFY(!library->property("visible").toBool());
        QTRY_COMPARE(backend.notes(), QStringList({"60","64"}));
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(!lesson->property("listening").toBool());
        QVERIFY(backend.notes().isEmpty());
        QTest::keyClick(window, Qt::Key_Escape);

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(PianoTests)
#include "piano_tests.moc"
