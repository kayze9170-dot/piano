import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1060
    height: 510
    minimumWidth: 480
    minimumHeight: 390
    visible: true
    title: "Piano"
    color: theme.background
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground
    readonly property bool narrow: width < 760
    readonly property color mint: theme.light ? "#16745d" : "#80dfbd"
    readonly property var names: ["C","C♯","D","D♯","E","F","F♯","G","G♯","A","A♯","B"]
    readonly property string letters: "ZSXDCVGBHNJMQ2W3ER5T6Y7UI"
    property bool ticking: false
    property int bpm: 96
    function pitch(n: int): string { return names[n%12] + (Math.floor(n/12)-1) }
    onTickingChanged: backend.tempo(ticking ? bpm : 0)
    onBpmChanged: if (ticking) backend.tempo(bpm)
    onActiveChanged: if (!active) backend.panic()
    function toggleLesson() {
        if (lesson.visible) lesson.exitLesson()
        else library.open()
    }
    Shortcut { sequence: "F3"; onActivated: library.visible ? library.close() : library.open() }
    Shortcut { sequence: "Return"; enabled: lesson.visible && !help.visible && !library.visible; onActivated: lesson.start(lesson.selection) }
    Shortcut { sequence: "Left"; enabled: !lesson.visible; onActivated: backend.shift(-1) }
    Shortcut { sequence: "Right"; enabled: !lesson.visible; onActivated: backend.shift(1) }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "F1"; onActivated: help.open() }
    Shortcut { sequence: "?"; onActivated: help.open() }
    Shortcut { sequence: "Escape"; enabled: !help.visible && !library.visible; onActivated: { if (lesson.visible) lesson.exitLesson(); else backend.panic() } }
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
        property color ink: win.mint
        signal hit()
        implicitHeight: 36
        implicitWidth: Math.max(win.narrow ? 29 : 36, caption.implicitWidth + (win.narrow ? 12 : 22))
        radius: theme.radius
        color: Qt.alpha(lit ? ink : theme.foreground, hover.pressed ? 0.25 : hover.containsMouse ? 0.16 : lit ? 0.13 : 0.07)
        border.color: lit ? ink : "transparent"
        opacity: enabled ? 1 : 0.38
        Label {
            id: caption
            anchors.centerIn: parent
            text: pad.label
            font.pixelSize: win.narrow ? 12 : 14
            font.weight: Font.DemiBold
            color: pad.lit ? pad.ink : theme.foreground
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
        anchors.margins: Math.min(28,win.width*0.022)
        spacing: 13
        RowLayout {
            LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: win.narrow ? 6 : 12
            Image { visible: win.width >= 580; source: "qrc:/piano.svg"; sourceSize: Qt.size(42,42) }
            Column {
                visible: win.width >= 545
                Label { text: "Piano"; font.pixelSize: 23; font.bold: true }
                Label { text: "YAMAHA  C5"; font.letterSpacing: 2; font.pixelSize: 10; color: win.mint }
            }
            Item { Layout.fillWidth: true }
            Pad {
                objectName: "lessonButton"
                label: lesson.visible ? qsTr("Free play") : qsTr("Learn")
                lit: lesson.visible
                onHit: win.toggleLesson()
            }
            Label { visible: !win.narrow; text: qsTr("Volume"); opacity: 0.78 }
            Slider {
                Layout.preferredWidth: Math.min(win.width*0.16,200)
                focusPolicy: Qt.NoFocus
                value: 0.8
                Material.accent: win.mint
                onMoved: backend.level(value)
            }
            Pad {
                label: backend.recording && !backend.filming ? qsTr("■  Stop") : "●  WAV"
                ink: theme.light ? "#b8213c" : "#ff8585"
                lit: true
                enabled: !backend.exporting && !backend.filming && (!backend.audioError || backend.recording)
                onHit: backend.record()
            }
            Pad {
                objectName: "videoButton"
                label: backend.filming ? qsTr("■  Stop") : "●  MP4"
                ink: backend.filming ? "#ff6868" : win.mint
                lit: true
                enabled: !backend.exporting && (backend.filming || (!backend.audioError && !backend.recording))
                onHit: backend.video()
            }
            Pad { label: "?"; onHit: help.open() }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Qt.alpha(theme.foreground,0.13) }
        RowLayout {
            LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: 5
            Pad {
                visible: lesson.visible
                label: qsTr("Lessons")
                onHit: library.open()
            }
            Label {
                visible: lesson.visible
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: lesson.titles[lesson.selection]
                elide: Text.ElideRight
                font.bold: true
                font.pixelSize: win.narrow ? 13 : 16
            }
            Pad { visible: lesson.visible; label: qsTr("Restart"); onHit: lesson.start(lesson.selection) }
            Pad { visible: !lesson.visible; label: "−"; enabled: backend.base>24; onHit: backend.shift(-1) }
            Label { visible: !lesson.visible; text: win.pitch(backend.base)+" – "+win.pitch(backend.base+24); horizontalAlignment: Text.AlignHCenter; Layout.preferredWidth: win.narrow ? 63 : 85; font.bold: true }
            Pad { visible: !lesson.visible; label: "+"; enabled: backend.base<84; onHit: backend.shift(1) }
            Item { visible: !lesson.visible; Layout.fillWidth: true }
            Pad { visible: !lesson.visible; label: qsTr("Sustain"); lit: backend.pedal; onHit: backend.sustain(!backend.pedal,false) }
            Item { visible: !lesson.visible; Layout.fillWidth: true }
            Pad { visible: !lesson.visible; label: qsTr("Metronome"); lit: win.ticking; onHit: win.ticking = !win.ticking }
            Pad { label: "−"; enabled: win.bpm>30; onHit: win.bpm = Math.max(30,win.bpm-(lesson.visible?5:1)) }
            Label { text: win.bpm+" BPM"; Layout.preferredWidth: win.narrow ? 66 : 78; horizontalAlignment: Text.AlignHCenter; font.bold: true }
            Pad { label: "+"; enabled: win.bpm<240; onHit: win.bpm = Math.min(240,win.bpm+(lesson.visible?5:1)) }
        }
        Practice {
            id: lesson
            visible: false
            keyRow: pianoKeys
            bpm: win.bpm
            suspended: library.visible || help.visible || (!win.active && Qt.platform.pluginName !== "offscreen")
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 240
            Layout.minimumHeight: 72
            Layout.bottomMargin: -13
        }
        Rectangle {
            id: board
            objectName: "board"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 205
            Layout.minimumHeight: 112
            LayoutMirroring.enabled: false
            color: "#121517"
            readonly property bool low: backend.base===24
            readonly property real unit: width/(low ? 17 : 15)
            Repeater {
                id: pianoKeys
                model: board.low ? 28 : 25
                delegate: Rectangle {
                    id: keycap
                    required property int index
                    readonly property int midi: backend.base+index-(board.low ? 3 : 0)
                    readonly property bool dark: win.names[midi%12].length>1
                    readonly property bool playing: backend.notes.includes(String(midi))
                    readonly property int slot: Math.floor(midi/12)*7 + [0,1,1,2,2,3,4,4,5,5,6,6][midi%12] - backend.base/12*7 + (board.low ? 2 : 0)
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
                        border.color: keycap.playing ? "#27be88" : "#ffb841"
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
                            visible: !lesson.visible && !library.visible
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: board.height<170 ? 4 : keycap.dark ? 10 : Math.min(36,board.height*0.06)
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 4
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: win.letters.charAt(keycap.midi-backend.base)
                                color: keycap.dark && !keycap.playing ? "#eeeeee" : "#192024"
                                font.bold: true
                                font.pixelSize: keycap.dark ? 14 : 18
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                visible: !keycap.dark && board.height>=145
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
            elide: Text.ElideMiddle
            font.pixelSize: win.narrow ? 12 : 14
            color: backend.audioError || backend.failed || backend.videoError ? "#e46565" : backend.notes.length ? win.mint : theme.foreground
            text: backend.audioError ? qsTr("Audio unavailable. Check the output device and restart Piano.")
                : backend.failed ? qsTr("Recording error. Check free disk space.")
                : backend.videoError ? qsTr("MP4 failed. Check FFmpeg. Audio: %1").arg(backend.saved)
                : backend.exporting ? qsTr("Saving MP4…")
                : lesson.visible && lesson.done ? qsTr("Enter to play again")
                : lesson.visible ? qsTr("Hold until the bar ends") + "    ·    " + lesson.passed + " / " + lesson.sequence.length
                : backend.notes.length ? backend.notes.map(n=>win.pitch(Number(n))).join("    ·    ")
                : backend.recording ? qsTr("Recording…") : backend.saved || qsTr("Z – M  /  Q – I     ·     Space  —  sustain     ·     ←  →  octave")
        }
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
        background: Rectangle { color: theme.background; border.color: theme.accent; radius: theme.radius }
        function choose(index: int) {
            close()
            win.bpm = lesson.tempos[index]
            lesson.start(index)
        }
        onOpened: {
            list.currentIndex = lesson.selection
            list.forceActiveFocus()
        }
        contentItem: ColumnLayout {
            spacing: 9
            RowLayout {
                Label { text: qsTr("Lessons"); font.bold: true; font.pixelSize: 21; Layout.fillWidth: true }
                Pad { label: "×"; onHit: library.close() }
            }
            ListView {
                id: list
                objectName: "lessonList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: backend.lastTake.length ? 8 : 7
                keyNavigationWraps: true
                Keys.onReturnPressed: library.choose(currentIndex)
                Keys.onEnterPressed: library.choose(currentIndex)
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: entry
                    required property int index
                    objectName: "lesson" + index
                    width: ListView.view.width
                    height: 54
                    color: Qt.alpha(win.mint, pointer.containsMouse ? 0.18 : ListView.isCurrentItem ? 0.10 : 0)
                    Rectangle { width: 3; height: parent.height-10; y: 5; color: win.mint; visible: entry.ListView.isCurrentItem }
                    Column {
                        x: 15
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        Label { text: lesson.titles[entry.index]; font.bold: true; font.pixelSize: 15 }
                        Label { text: lesson.details[entry.index]; opacity: 0.75; font.pixelSize: 12 }
                    }
                    Label {
                        anchors.right: parent.right
                        anchors.rightMargin: 17
                        anchors.verticalCenter: parent.verticalCenter
                        text: lesson.tempos[entry.index] + " BPM    ▸"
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
        background: Rectangle { color: theme.background; border.color: theme.accent; radius: theme.radius }
        contentItem: Column {
            spacing: 13
            Label { text: qsTr("Keyboard shortcuts"); font.pixelSize: 22; font.bold: true }
            Label { text: qsTr("Z S X D C V G B H N J M   —   lower octave") }
            Label { text: qsTr("Q 2 W 3 E R 5 T 6 Y 7 U I   —   upper octave") }
            Label { text: qsTr("Space   —   hold sustain     ·     ← →   —   shift octave") }
            Label { text: qsTr("F2   —   metronome     ·     F4   —   record WAV") }
            Label { text: qsTr("F3   —   lessons     ·     Enter   —   restart") }
            Label { text: qsTr("F5   —   record video with sound (MP4)") }
            Label { text: qsTr("Esc   —   release notes     ·     Ctrl+Q   —   quit") }
            Label { text: "Salamander Grand Piano  ·  Alexander Holm  ·  CC BY 3.0"; opacity: 0.65; font.pixelSize: 12 }
            Pad { label: qsTr("Close"); onHit: help.close() }
        }
    }
}
