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

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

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

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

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
        const auto home = qgetenv("HOME");
        Backend b;
        b.startAudio();
        QVERIFY(!b.audioError());
        qputenv("HOME",temp.path().toUtf8());
        b.record();
        qputenv("HOME",home);
        QVERIFY(b.recording());
        QTest::qWait(350);
        b.record();
        QVERIFY(!b.failed());
        QVERIFY(QFileInfo(b.saved()).size()>4800);
    }

    void videoRecording() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend piano;
        const auto home = qgetenv("HOME");
        qputenv("HOME", dir.path().toUtf8());
        piano.video();
        qputenv("HOME", home);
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
        const auto home=qgetenv("HOME");
        qputenv("HOME",temp.path().toUtf8());
        QString path;
        {
            Backend b;
            b.record();
            QVERIFY(b.recording());
            path=b.saved();
            b.press(1,60);
            std::array<float,4800> out{};
            b.render(out);
        }
        qputenv("HOME",home);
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
    }

    void themeReachesHyprlandOnceItListens() {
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
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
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
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend;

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
        QCOMPARE(list->property("count").toInt(), 7);
        QTest::keyClick(window, Qt::Key_Down);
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

        const auto oldHome = qgetenv("HOME");
        qputenv("HOME", dir.path().toUtf8());
        backend.record();
        qputenv("HOME", oldHome);
        QVERIFY(backend.recording());
        std::array<float, 24000> samples{};
        backend.press(1,60);
        backend.press(2,64);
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
        QCOMPARE(list->property("count").toInt(),8);
        list->setProperty("currentIndex",7);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(lesson->property("selection").toInt(),7);
        window->setProperty("bpm",240);
        QTRY_VERIFY(!library->property("visible").toBool());
        QTest::keyPress(window,Qt::Key_Q);
        QTRY_VERIFY(lesson->property("done").toBool());
        QCOMPARE(lesson->property("passed").toInt(),2);
        QCOMPARE(lesson->property("hits").toInt(),1);
        QTest::keyRelease(window,Qt::Key_Q);
        QTest::keyClick(window,Qt::Key_Escape);
        QCOMPARE(backend.base(),60);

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
