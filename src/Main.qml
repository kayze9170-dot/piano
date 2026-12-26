import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: win
    width: 1060
    height: 510
    minimumWidth: 480
    minimumHeight: 390
    visible: true
    title: "Keyfable"
    color: theme.background
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground
    readonly property bool narrow: width < 760
    readonly property color mint: theme.light ? "#16745d" : "#80dfbd"
    readonly property color muted: Qt.tint(theme.foreground, Qt.alpha(theme.background, 0.25))
    readonly property color surface: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.045))
    readonly property color outline: Qt.alpha(theme.foreground, 0.12)
    readonly property color recordInk: theme.light ? "#a42639" : "#ff9292"
    readonly property int corner: Math.max(6, theme.radius)
    readonly property var names: ["C","C♯","D","D♯","E","F","F♯","G","G♯","A","A♯","B"]
    readonly property string letters: "ZSXDCVGBHNJMQ2W3ER5T6Y7UI"
    property bool ticking: false
    property int bpm: 96
    function pitch(n: int): string { return names[n%12] + (Math.floor(n/12)-1) }
    readonly property int metronomeBpm: ticking && !(lesson.visible && lesson.guided) ? bpm : 0
    readonly property bool wideLesson: lesson.visible && lesson.displayEnd > lesson.displayBase+24
    onMetronomeBpmChanged: backend.tempo(metronomeBpm)
    onActiveChanged: if (!active) backend.releaseInputs()
    function toggleLesson() {
        if (lesson.visible) lesson.exitLesson()
        else library.open()
    }
    readonly property var instruments: ["Yamaha C5", qsTr("Felt piano"), qsTr("Bright grand"),
                                        qsTr("Electric piano"), qsTr("Bell piano")]
    Shortcut { sequence: "F6"; onActivated: sounds.visible ? sounds.close() : sounds.open() }
    Shortcut { sequence: "F3"; onActivated: library.visible ? library.close() : library.open() }
    Shortcut { sequence: "Return"; enabled: lesson.visible && !help.visible && !library.visible && !sounds.visible; onActivated: lesson.start(lesson.selection) }
    Shortcut { sequence: "Left"; enabled: !sounds.visible && !library.visible && (!lesson.visible || (wideLesson && backend.base > lesson.displayBase)); onActivated: backend.shift(-1) }
    Shortcut { sequence: "Right"; enabled: !sounds.visible && !library.visible && (!lesson.visible || (wideLesson && backend.base+24 < lesson.displayEnd)); onActivated: backend.shift(1) }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "F1"; onActivated: help.open() }
    Shortcut { sequence: "?"; onActivated: help.open() }
    Shortcut { sequence: "Escape"; enabled: !help.visible && !library.visible && !sounds.visible; onActivated: { if (lesson.visible) lesson.exitLesson(); else backend.panic() } }
    Shortcut { sequence: "F2"; onActivated: win.ticking = !win.ticking }
    onClosing: {
        if (backend.filming) backend.video()
        else if (backend.recording) backend.record()
    }
    Shortcut { sequence: "F5"; enabled: !backend.exporting && (!backend.recording || backend.filming); onActivated: backend.video() }
    Shortcut { sequence: "F4"; enabled: !backend.exporting && !backend.filming; onActivated: backend.record() }
    component Pad: Rectangle {
        id: pad
        property string label
        property bool lit: false
        property bool primary: false
        property color ink: win.mint
        property string description: label
        signal hit()
        implicitHeight: win.narrow ? 32 : 36
        implicitWidth: Math.max(implicitHeight, caption.implicitWidth + (win.narrow ? 14 : 22))
        radius: win.corner
        color: primary ? Qt.tint(win.mint, Qt.alpha(theme.background, hover.containsMouse ? 0.16 : 0))
            : Qt.alpha(lit ? ink : theme.foreground, hover.pressed ? 0.22 : hover.containsMouse ? 0.13 : lit ? 0.12 : 0.045)
        border.color: lit ? Qt.alpha(ink, 0.5) : win.outline
        opacity: enabled ? 1 : 0.38
        Accessible.role: Accessible.Button
        Accessible.name: description
        Accessible.onPressAction: if (enabled) hit()
        Label {
            id: caption
            anchors.centerIn: parent
            text: pad.label
            font.pixelSize: win.narrow ? 12 : 14
            font.weight: Font.DemiBold
            color: pad.primary ? (theme.light ? "white" : "#102720") : pad.lit ? pad.ink : theme.foreground
        }
        MouseArea {
            id: hover
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: pad.hit()
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: win.narrow ? 12 : 24
        spacing: 12
        RowLayout {
            LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: win.narrow ? 6 : 12
            RowLayout {
                spacing: win.narrow ? 6 : 10
                Image { source: "qrc:/keyfable.svg"; sourceSize: win.narrow ? Qt.size(28,28) : Qt.size(38,38) }
                Label { text: win.title; font.pixelSize: win.narrow ? 19 : 26; font.weight: Font.DemiBold }
            }
            Item { Layout.fillWidth: true }
            Pad {
                id: instrumentButton
                objectName: "instrumentButton"
                label: (win.width < 620 ? "♫" : win.instruments[backend.instrument]) + "  ▾"
                description: win.instruments[backend.instrument] + " · F6"
                lit: sounds.visible
                onHit: sounds.open()
                ToolTip.visible: instrumentHover.hovered && !sounds.visible
                ToolTip.text: win.instruments[backend.instrument] + "  ·  F6"
                HoverHandler { id: instrumentHover }
                Popup {
                    id: sounds
                    focus: true
                    function step(delta) {
                        const count = win.instruments.length
                        backend.instrument = (backend.instrument + delta + count) % count
                    }
                    exit: null
                    y: instrumentButton.height + 4
                    width: 230
                    padding: 6
                    background: Rectangle {
                        color: win.surface
                        border.color: win.outline
                        radius: win.corner
                    }
                    contentItem: Column {
                        focus: true
                        Keys.onDownPressed: sounds.step(1)
                        Keys.onUpPressed: sounds.step(-1)
                        Keys.onRightPressed: sounds.step(1)
                        Keys.onLeftPressed: sounds.step(-1)
                        Keys.onReturnPressed: sounds.close()
                        Keys.onEnterPressed: sounds.close()
                        Repeater {
                            model: win.instruments
                            MenuItem {
                                required property int index
                                required property string modelData
                                width: parent.width
                                focusPolicy: Qt.NoFocus
                                text: (backend.instrument === index ? "✓   " : "      ") + modelData
                                Material.foreground: backend.instrument === index ? win.mint : theme.foreground
                                onTriggered: {
                                    backend.instrument = index
                                    sounds.close()
                                }
                            }
                        }
                    }
                }
            }
            Label { visible: win.width >= 880; text: qsTr("Volume"); color: win.muted }
            Slider {
                Layout.preferredWidth: win.narrow ? 65 : Math.min(win.width*0.12,140)
                Layout.minimumWidth: 42
                focusPolicy: Qt.NoFocus
                Accessible.name: qsTr("Volume")
                value: 0.8
                Material.accent: win.mint
                onMoved: backend.level(value)
            }
            Pad {
                label: backend.recording && !backend.filming ? qsTr("■  Stop") : "●  WAV"
                ink: win.recordInk
                lit: backend.recording && !backend.filming
                enabled: !backend.exporting && !backend.filming && (!backend.audioError || backend.recording)
                onHit: backend.record()
            }
            Pad {
                objectName: "videoButton"
                label: backend.filming ? qsTr("■  Stop") : "●  MP4"
                ink: win.recordInk
                lit: backend.filming
                enabled: !backend.exporting && (backend.filming || (!backend.audioError && !backend.recording))
                onHit: backend.video()
            }
            Pad { label: "?"; description: qsTr("Keyboard shortcuts"); onHit: help.open() }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: win.outline }
        RowLayout {
            visible: lesson.visible
            LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: lesson.titleFor(lesson.selection)
                elide: Text.ElideRight
                font.weight: Font.DemiBold
                font.pixelSize: win.narrow ? 18 : 22
            }
            Pad { label: qsTr("Lessons"); onHit: library.open() }
        }
        RowLayout {
            LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: 5
            Pad {
                objectName: "lessonButton"
                label: lesson.visible ? qsTr("Free play") : qsTr("Lessons")
                primary: !lesson.visible
                onHit: win.toggleLesson()
            }
            Item { visible: lesson.visible; Layout.fillWidth: true }
            Pad {
                visible: lesson.visible
                objectName: "listenButton"
                label: lesson.listening && !lesson.done ? qsTr("Practice") : qsTr("Listen")
                lit: lesson.listening && !lesson.done
                onHit: lesson.start(lesson.selection, !lesson.listening || lesson.done)
            }
            Pad { visible: lesson.visible && !win.narrow && !lesson.listening; label: qsTr("Restart"); onHit: lesson.start(lesson.selection) }
            Pad {
                visible: lesson.visible && !lesson.listening
                objectName: "waitButton"
                label: qsTr("Wait mode")
                lit: lesson.waitMode
                onHit: {
                    lesson.waitMode = !lesson.waitMode
                    lesson.start(lesson.selection)
                }
            }
            Item { visible: !lesson.visible; Layout.fillWidth: true }
            RowLayout {
                visible: !lesson.visible
                spacing: 4
                Pad { label: "−"; description: qsTr("Lower octave"); enabled: backend.base>24; onHit: backend.shift(-1) }
                Label { text: win.pitch(backend.base)+" – "+win.pitch(backend.base+24); horizontalAlignment: Text.AlignHCenter; Layout.preferredWidth: win.narrow ? 58 : 76; font.weight: Font.DemiBold }
                Pad { label: "+"; description: qsTr("Higher octave"); enabled: backend.base<84; onHit: backend.shift(1) }
            }
            Item { visible: !lesson.visible; Layout.fillWidth: true }
            Pad { visible: !lesson.visible; label: qsTr("Sustain"); lit: backend.pedal; onHit: backend.sustain(!backend.pedal,false) }
            Item { visible: !lesson.visible; Layout.preferredWidth: win.narrow ? 0 : 9 }
            RowLayout {
                visible: !lesson.visible || !lesson.guided
                spacing: 4
                Pad {
                    visible: !lesson.visible
                    label: win.width < 570 ? "♩" : qsTr("Metronome")
                    description: qsTr("Metronome")
                    lit: win.ticking
                    ToolTip.text: qsTr("Metronome") + " · F2"
                    ToolTip.visible: tempoHover.hovered
                    HoverHandler { id: tempoHover }
                    onHit: win.ticking = !win.ticking
                }
                Pad { label: "−"; description: qsTr("Slower"); enabled: win.bpm>30; onHit: win.bpm = Math.max(30,win.bpm-(lesson.visible?5:1)) }
                Label { text: win.bpm+" BPM"; Layout.preferredWidth: win.narrow ? 60 : 72; horizontalAlignment: Text.AlignHCenter; font.weight: Font.DemiBold }
                Pad { label: "+"; description: qsTr("Faster"); enabled: win.bpm<240; onHit: win.bpm = Math.min(240,win.bpm+(lesson.visible?5:1)) }
            }
        }
        Practice {
            id: lesson
            visible: false
            keyRow: pianoKeys
            firstKey: board.firstKey
            whiteKeys: board.whiteKeys
            bpm: win.bpm
            suspended: library.visible || help.visible || (!win.active && Qt.platform.pluginName !== "offscreen")
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 240
            Layout.minimumHeight: 88
            Layout.bottomMargin: -12
            color: theme.light ? "#e7f0ed" : "#141e21"
            gridColor: Qt.alpha(theme.foreground, 0.09)
            accent: win.mint
        }
        Rectangle {
            id: board
            objectName: "board"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 205
            Layout.minimumHeight: lesson.visible ? 96 : 112
            LayoutMirroring.enabled: false
            color: "#121517"
            readonly property int displayBase: lesson.visible ? lesson.displayBase : backend.base
            readonly property int lastKey: lesson.visible ? lesson.displayEnd : backend.base+24
            readonly property bool low: displayBase === 24
            readonly property int firstKey: low ? 21 : displayBase
            readonly property int whiteKeys: Math.max(1,(lastKey-displayBase)/12*7+1+(low ? 2 : 0))
            readonly property real unit: width/whiteKeys
            Repeater {
                id: pianoKeys
                model: Math.max(0,board.lastKey-board.firstKey+1)
                delegate: Rectangle {
                    id: keycap
                    required property int index
                    readonly property int midi: board.firstKey+index
                    readonly property string hint: win.letters.charAt(midi-backend.base) || win.pitch(midi)
                    readonly property bool dark: win.names[midi%12].length>1
                    readonly property bool playing: backend.notes.includes(String(midi))
                    readonly property int slot: Math.floor(midi/12)*7 + [0,1,1,2,2,3,4,4,5,5,6,6][midi%12] - board.displayBase/12*7 + (board.low ? 2 : 0)
                    x: (slot-(dark ? 0.31 : 0))*board.unit+1
                    width: board.unit*(dark ? 0.62 : 1)-2
                    height: board.height*(dark ? 0.60 : 1)
                    z: dark ? 2 : 1
                    radius: 4
                    color: dark ? "#07090c" : "#aaa9a5"
                    Rectangle {
                        z: 3
                        anchors.fill: parent
                        radius: 4
                        visible: lesson.visible && lesson.targets.includes(keycap.midi)
                        color: Qt.alpha(border.color,0.25)
                        border.width: 3
                        border.color: lesson.matched.includes(keycap.midi) ? "#27be88" : "#ffb841"
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.bottomMargin: keycap.playing ? 2 : keycap.dark ? 9 : 6
                        anchors.margins: 1
                        radius: 3
                        gradient: Gradient {
                            GradientStop { position: 0; color: keycap.playing ? "#58b696" : keycap.dark ? "#101215" : "#cfcec9" }
                            GradientStop { position: 0.14; color: keycap.playing ? "#74d7b4" : keycap.dark ? "#1b1e23" : "#f3f2ed" }
                            GradientStop { position: 1; color: keycap.playing ? "#aaf0d7" : keycap.dark ? "#34383d" : "#fffffc" }
                        }
                        Column {
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: board.height<170 ? 4 : keycap.dark ? 10 : Math.min(36,board.height*0.06)
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 4
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                objectName: "keyHint" + keycap.midi
                                text: win.letters.charAt(keycap.midi-backend.base)
                                color: keycap.dark && !keycap.playing ? "#eeeeee" : "#192024"
                                font.bold: true
                                font.pixelSize: Math.max(6,Math.min(keycap.width*0.8,keycap.dark ? 14 : 18))
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                visible: !keycap.dark && board.height>=145 && keycap.width>=22
                                text: win.pitch(keycap.midi)
                                color: "#50575d"
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }
            MouseArea {
                anchors.fill: parent
                z: 4
                function playAt(px: real, py: real) {
                    let hit = null
                    for (let k of board.children) {
                        if (k === this || k.midi === undefined) continue
                        if (px>=k.x-1 && px<k.x+k.width+1 && py>=0 && py<k.height && (!hit || hit.z<k.z)) hit=k
                    }
                    if (hit) backend.press(-1,hit.midi)
                    else backend.release(-1)
                }
                onPressed: mouse => playAt(mouse.x,mouse.y)
                onPositionChanged: mouse => { if (pressed) playAt(mouse.x,mouse.y) }
                onReleased: backend.release(-1)
                onCanceled: backend.release(-1)
            }
        }
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: win.narrow ? 12 : 14
            color: backend.audioError || backend.failed || backend.videoError || backend.recording ? win.recordInk
                : backend.notes.length ? win.mint : win.muted
            text: backend.audioError ? qsTr("Audio unavailable. Check the output device and restart Keyfable.")
                : backend.failed ? qsTr("Recording error. Check free disk space.")
                : backend.videoError ? qsTr("MP4 failed. Check FFmpeg. Audio: %1").arg(backend.saved)
                : backend.exporting ? qsTr("Saving MP4…")
                : lesson.visible && lesson.listening ? lesson.titleFor(lesson.selection) + "    ·    " + qsTr("Enter to practice")
                : lesson.visible && lesson.done ? qsTr("Enter to play again")
                : lesson.visible ? (lesson.waiting ? qsTr("Press the highlighted keys")
                    : win.wideLesson ? qsTr("← →  Shift the typing keys")
                    : lesson.waitMode ? qsTr("Wait mode") : qsTr("Hold until the bar ends"))
                    + "    ·    " + lesson.passed + " / " + lesson.sequence.length
                : backend.notes.length ? backend.notes.map(n=>win.pitch(Number(n))).join("    ·    ")
                : backend.recording ? qsTr("Recording…") : backend.saved || qsTr("Z – M  /  Q – I     ·     Space  —  sustain     ·     ←  →  octave")
        }
    }
    FileDialog {
        id: midiDialog
        objectName: "midiDialog"
        title: qsTr("Import MIDI")
        nameFilters: [qsTr("MIDI files (*.mid *.midi *.MID *.MIDI)")]
        onAccepted: library.importMidi(selectedFile)
    }
    Popup {
        id: library
        objectName: "library"
        anchors.centerIn: parent
        modal: true
        focus: true
        width: Math.min(540,win.width-30)
        height: Math.min(win.height-28,88+list.count*54)
        padding: 15
        background: Rectangle { color: win.surface; border.color: win.outline; radius: win.corner }
        property bool midiError: false
        readonly property var lessons: lesson.lessonOrder.concat(
            backend.lastTake.length ? [lesson.recordingId] : [],
            lesson.midiSongs.map((song, index) => lesson.firstMidiId + index))
        function importMidi(url) {
            const song = backend.loadMidi(url)
            midiError = !song.notes
            if (midiError) return
            const path = url.toString()
            const songs = lesson.midiSongs.slice()
            let index = songs.findIndex(item => item.path === path)
            if (index === -1) index = songs.length
            songs[index] = {path: path, title: song.title, notes: song.notes, bpm: song.bpm}
            lesson.midiSongs = songs
            list.currentIndex = lessons.indexOf(lesson.firstMidiId + index)
            list.positionViewAtIndex(list.currentIndex, ListView.Contain)
            list.forceActiveFocus()
        }
        function choose(index, preview) {
            if (index < 0 || index >= lessons.length) return
            const id = lessons[index]
            close()
            win.bpm = lesson.tempoFor(id)
            lesson.start(id, preview)
        }
        onOpened: {
            midiError = false
            list.currentIndex = lessons.indexOf(lesson.selection)
            list.forceActiveFocus()
        }
        contentItem: ColumnLayout {
            spacing: 9
            RowLayout {
                Label { text: qsTr("Lessons"); font.bold: true; font.pixelSize: 21; Layout.fillWidth: true }
                Pad { label: qsTr("Import MIDI"); onHit: midiDialog.open() }
                Pad { label: "×"; description: qsTr("Close"); onHit: library.close() }
            }
            Label {
                visible: library.midiError
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: theme.foreground
                text: qsTr("Could not import this MIDI file. Choose a valid MIDI file with playable notes.")
            }
            ListView {
                id: list
                objectName: "lessonList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: library.lessons
                keyNavigationWraps: true
                Keys.onReturnPressed: library.choose(currentIndex)
                Keys.onEnterPressed: library.choose(currentIndex)
                Keys.onRightPressed: library.choose(currentIndex, true)
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: entry
                    required property int index
                    required property int modelData
                    objectName: "lesson" + index
                    width: ListView.view.width
                    height: 54
                    radius: win.corner
                    color: Qt.alpha(win.mint, pointer.containsMouse ? 0.17 : ListView.isCurrentItem ? 0.10 : 0)
                    Rectangle { width: 3; height: parent.height-16; y: 8; radius: 1.5; color: win.mint; visible: entry.ListView.isCurrentItem }
                    Column {
                        x: 15
                        width: speed.x-x-8
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        Label { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: lesson.titleFor(entry.modelData); font.bold: true; font.pixelSize: 15 }
                        Label { width: parent.width; elide: Text.ElideRight; text: lesson.detailFor(entry.modelData); opacity: 0.75; font.pixelSize: 12 }
                    }
                    Label {
                        id: speed
                        anchors.right: previewButton.left
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: lesson.tempoFor(entry.modelData) + " BPM"
                        color: win.mint
                        font.pixelSize: 13
                    }
                    MouseArea {
                        id: pointer
                        hoverEnabled: true
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: library.choose(entry.index)
                    }
                    Pad {
                        id: previewButton
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        label: qsTr("Listen")
                        onHit: library.choose(entry.index, true)
                    }
                }
            }
        }
    }
    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: parent
        modal: true
        focus: true
        padding: 26
        background: Rectangle { color: win.surface; border.color: win.outline; radius: win.corner }
        contentItem: Column {
            spacing: win.height < 450 ? 5 : 11
            Label { text: qsTr("Keyboard shortcuts"); font.pixelSize: 22; font.bold: true }
            Label { text: qsTr("Z S X D C V G B H N J M   —   lower octave") }
            Label { text: qsTr("Q 2 W 3 E R 5 T 6 Y 7 U I   —   upper octave") }
            Label { text: qsTr("Space   —   hold sustain     ·     ← →   —   shift octave") }
            Label { text: qsTr("Shift+Space   —   toggle sustain") }
            Label { text: qsTr("F2   —   metronome     ·     F4   —   record WAV") }
            Label { text: qsTr("F3   —   lessons     ·     Enter   —   restart") }
            Label { text: qsTr("F6   —   choose piano") }
            Label { text: qsTr("F5   —   record video with sound (MP4)") }
            Label { text: qsTr("Esc   —   release notes     ·     Ctrl+Q   —   quit") }
            Label { text: "Salamander Grand Piano  ·  Alexander Holm  ·  CC BY 3.0"; opacity: 0.65; font.pixelSize: 12 }
            Pad { label: qsTr("Close"); onHit: help.close() }
        }
    }
}
