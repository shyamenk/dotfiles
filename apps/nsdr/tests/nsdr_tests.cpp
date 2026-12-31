#include <QDir>
#include <QFile>
#include <QJsonArray>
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
#include <QSignalSpy>
#include <QtTest>

#include <cmath>

#include "backend.h"
#include "sound.h"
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

class NSDRTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void sessionLastsTenMinutes() {
        Backend backend;
        QCOMPARE(backend.stepCount(), 8);
        QCOMPARE(backend.total(), 600);
        QCOMPARE(backend.remaining(), 600);
        QVERIFY(!backend.started());
    }

    void toggleStartsPausesAndResumes() {
        Backend backend;
        QSignalSpy chimes(&backend, &Backend::chime);
        backend.toggle();
        QVERIFY(backend.started());
        QVERIFY(backend.running());
        QCOMPARE(chimes.count(), 1);
        backend.toggle();
        QVERIFY(!backend.running());
        QVERIFY(backend.started());
        // A paused session doesn't move.
        backend.advance(0);
        backend.toggle();
        QVERIFY(backend.running());
        QCOMPARE(chimes.count(), 1);
    }

    void clockMovesThroughTheStepsWithABellEach() {
        Backend backend;
        QSignalSpy chimes(&backend, &Backend::chime);
        backend.advance(5000);
        QCOMPARE(backend.elapsed(), 0); // not started yet
        backend.toggle();
        backend.advance(39000);
        QCOMPARE(backend.step(), 0);
        QCOMPARE(backend.stepRemaining(), 1);
        backend.advance(1000);
        QCOMPARE(backend.step(), 1);
        QCOMPARE(chimes.count(), 2);
        QCOMPARE(backend.remaining(), 560);
    }

    void sessionEndsWithThreeBells() {
        Backend backend;
        QSignalSpy chimes(&backend, &Backend::chime);
        backend.toggle();
        backend.advance(700000);
        QVERIFY(backend.finished());
        QVERIFY(!backend.running());
        QCOMPARE(backend.remaining(), 0);
        QCOMPARE(chimes.last().first().toInt(), 3);
        // Space after the end starts over.
        backend.toggle();
        QVERIFY(backend.running());
        QVERIFY(!backend.finished());
        QCOMPARE(backend.elapsed(), 0);
    }

    void nextAndPreviousMoveBetweenSteps() {
        Backend backend;
        backend.next();
        QVERIFY(backend.running());
        QCOMPARE(backend.step(), 0);
        backend.next();
        QCOMPARE(backend.step(), 1);
        QCOMPARE(backend.elapsed(), 40);
        // Into a step, back goes to its start; at its start, to the one before.
        backend.advance(10000);
        backend.previous();
        QCOMPARE(backend.step(), 1);
        QCOMPARE(backend.elapsed(), 40);
        backend.previous();
        QCOMPARE(backend.step(), 0);
        backend.jumpTo(7);
        backend.next();
        QVERIFY(backend.finished());
        backend.restart();
        QVERIFY(!backend.started());
        QCOMPARE(backend.step(), 0);
    }

    void pickingAStepStartsTheSession() {
        Backend backend;
        backend.jumpTo(3);
        QVERIFY(backend.running());
        QCOMPARE(backend.step(), 3);
        QCOMPARE(backend.elapsed(), 40 + 60 + 60);
    }

    void synthIsQuietUntilAsked() {
        QAudioFormat format;
        format.setSampleRate(48000);
        format.setChannelCount(2);
        format.setSampleFormat(QAudioFormat::Float);
        Synth synth(format);
        std::vector<float> buffer(48000 * 2);
        synth.render(buffer.data(), 48000);
        for (float s : buffer)
            QCOMPARE(s, 0.0f);
        QVERIFY(!synth.audible());
    }

    void synthPlaysTheDroneAndTheBellWithinRange() {
        QAudioFormat format;
        format.setSampleRate(48000);
        format.setChannelCount(2);
        format.setSampleFormat(QAudioFormat::Float);
        Synth synth(format);
        synth.setVolume(1);
        std::vector<float> buffer(48000 * 2);

        synth.strike(3);
        synth.render(buffer.data(), 48000);
        float peak = 0;
        for (float s : buffer)
            peak = std::max(peak, std::abs(s));
        QVERIFY(peak > 0.05f);
        QVERIFY(peak <= 1.0f);
        QVERIFY(synth.audible());

        synth.setAmbient(true);
        double energy = 0;
        for (int second = 0; second < 4; ++second) {
            synth.render(buffer.data(), 48000);
            for (float s : buffer) {
                QVERIFY(std::isfinite(s) && std::abs(s) <= 1.0f);
                energy += s * s;
            }
        }
        QVERIFY(energy > 100);
    }

    void voiceClipReadsAWav() {
        // A 16-bit mono WAV with a stray chunk before its data, as some tools write.
        QByteArray wav = "RIFF____WAVEfmt ";
        auto u32 = [&](quint32 v) { wav.append(reinterpret_cast<const char *>(&v), 4); };
        auto u16 = [&](quint16 v) { wav.append(reinterpret_cast<const char *>(&v), 2); };
        u32(16); u16(1); u16(1); u32(22050); u32(44100); u16(2); u16(16);
        wav += "LIST"; u32(2); wav += "xx";
        wav += "data"; u32(6); u16(0); u16(16384); u16(quint16(-32768));
        const auto clip = VoiceClip::fromWav(wav);
        QVERIFY(clip);
        QCOMPARE(clip->rate, 22050);
        QCOMPARE(clip->samples.size(), size_t(3));
        QCOMPARE(clip->samples[1], 0.5f);
        QCOMPARE(clip->samples[2], -1.0f);
        QVERIFY(!VoiceClip::fromWav("not a wav"));
    }

    void everyStepHasItsRecording() {
        // The recordings read the words on screen: each line's body is a
        // string the window shows.
        QFile script(QFINDTESTDATA("../share/voice/script.json"));
        QVERIFY(script.open(QIODevice::ReadOnly));
        const QJsonArray lines = QJsonDocument::fromJson(script.readAll()).array();
        QCOMPARE(lines.size(), Backend::stepDurations().size() + 1);
        const QJsonObject english = readCatalog(QFINDTESTDATA("../src/i18n/en.json"));
        for (int i = 0; i < lines.size(); ++i) {
            const QJsonObject line = lines[i].toObject();
            QVERIFY2(english.contains(line["body"].toString()), qPrintable(line["file"].toString()));
            QVERIFY(line["text"].toString().endsWith(line["body"].toString()));
            QFile wav(":/voice/" + line["file"].toString());
            QVERIFY2(wav.open(QIODevice::ReadOnly), qPrintable(wav.fileName()));
            const auto clip = VoiceClip::fromWav(wav.readAll());
            QVERIFY(clip);
            // Each line, after the bell, ends with time to rest before the next bell.
            const int step = i < Backend::stepDurations().size() ? Backend::stepDurations()[i] : 60;
            QVERIFY2(clip->seconds() + 2 + 8 < step, qPrintable(line["file"].toString()));
        }
    }

    void synthSpeaksOverQuieterMusic() {
        QAudioFormat format;
        format.setSampleRate(48000);
        format.setChannelCount(2);
        format.setSampleFormat(QAudioFormat::Float);
        Synth synth(format);
        synth.setVolume(1);
        auto clip = std::make_shared<VoiceClip>();
        clip->rate = 24000;
        clip->samples.assign(24000, 0.5f); // one second
        std::vector<float> buffer(48000 * 2);

        synth.speak(clip, 0.5);
        synth.render(buffer.data(), 12000); // the first quarter second: waiting
        QCOMPARE(buffer[0], 0.0f);
        QVERIFY(synth.speaking());
        synth.render(buffer.data(), 48000);
        QVERIFY(std::abs(buffer[2 * 40000] - std::tanh(0.45f)) < 0.01f);

        // Paused, it holds its place and says nothing.
        synth.setVoicePaused(true);
        synth.render(buffer.data(), 48000);
        QCOMPARE(buffer[2 * 100], 0.0f);
        QVERIFY(synth.speaking());
        synth.setVoicePaused(false);
        synth.render(buffer.data(), 48000);
        QVERIFY(!synth.speaking());

        synth.speak(clip, 0);
        synth.speak(nullptr, 0);
        synth.render(buffer.data(), 100);
        QVERIFY(!synth.speaking());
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
        Sound sound;
        sound.setSilent(true);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("sound", &sound);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *eyebrow = item(window->contentItem(), "eyebrow");
        auto *title = item(window->contentItem(), "title");
        QVERIFY(eyebrow && title);
        QCOMPARE(eyebrow->property("text").toString(), QString("10-MINUTE PROTOCOL"));
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(backend.running());
        QCOMPARE(eyebrow->property("text").toString(), QString("STEP 1 OF 8"));
        QCOMPARE(title->property("text").toString(), QString("Get into position"));
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(backend.step(), 1);
        QCOMPARE(title->property("text").toString(), QString("The calming breath"));
        QCOMPARE(item(window->contentItem(), "dialCaption")->property("text").toString(), QString("Breathe in"));
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(!backend.running());
        QCOMPARE(item(window->contentItem(), "dialCaption")->property("text").toString(), QString("Paused"));

        // A step in the sidebar can be picked with the mouse.
        auto *row = item(window->contentItem(), "step5");
        QVERIFY(row);
        QTest::mouseClick(window, Qt::LeftButton, {}, row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
        QCOMPARE(backend.step(), 5);

        QTest::keyClick(window, Qt::Key_M);
        QVERIFY(!sound.enabled());
        QTest::keyClick(window, Qt::Key_Down);
        QCOMPARE(qRound(sound.volume() * 10), 6);

        // The play button's glyph reads on the accent.
        auto *play = item(window->contentItem(), "playButton");
        QVERIFY(play);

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

QTEST_MAIN(NSDRTests)
#include "nsdr_tests.moc"
