import QtQuick

Rectangle {
    id: lane
    color: "#141d23"
    clip: true
    objectName: "practice"
    property var sequence: []
    property int selection: 0
    property int step: 0
    property int errors: 0
    property int wrong: -1
    property int previousBase: 48
    property int bpm: 80
    property real distance: 0
    property bool fullDrop: false
    property bool suspended: false
    required property string letters
    required property var keyRow
    readonly property var titles: [qsTr("C major"), qsTr("Ode to Joy"), qsTr("Twinkle, Twinkle"), qsTr("Black keys"), qsTr("My recording")]
    readonly property int count: backend.lastTake.length ? 5 : 4
    readonly property bool done: step >= sequence.length
    readonly property int target: done ? -1 : sequence[step]
    readonly property bool waiting: visible && !done && distance === 0
    readonly property real unit: width / (backend.base === 24 ? 17 : 15)
    readonly property real line: height - 3
    readonly property real stride: Math.max(22, Math.min(74, Math.ceil(line / 4)))
    readonly property color accent: "#80dfbd"

    function positionFor(note: int): int {
        if (note < 24) return 24
        if (note >= backend.base && note <= backend.base + 24) return backend.base
        return Math.min(84, Math.floor(note/12)*12)
    }
    function moveTo(base: int) {
        if (base !== backend.base) backend.shift((base-backend.base)/12)
    }
    function start(id: int) {
        fall.stop()
        if (!visible) previousBase = backend.base
        backend.panic()
        visible = true
        selection = id
        step = 0
        errors = 0
        wrong = -1
        const drills = [
            [60,62,64,65,67,69,71,72,71,69,67,65,64,62,60],
            [64,64,65,67,67,65,64,62,60,60,62,64,64,62,62,64,64,65,67,67,65,64,62,60,60,62,64,62,60,60],
            [60,60,67,67,69,69,67,65,65,64,64,62,62,60,67,67,65,65,64,64,62,67,67,65,65,64,64,62,60,60,67,67,69,69,67,65,65,64,64,62,62,60],
            [49,51,54,56,58,61,63,66,68,70,68,66,63,61,58,56,54,51,49]
        ]
        sequence = id === 4 ? Array.from(backend.lastTake) : drills[id]
        moveTo(48)
        advance(true)
    }
    function exitLesson() {
        fall.stop()
        visible = false
        backend.panic()
        moveTo(previousBase)
    }
    function advance(intro: bool) {
        if (done) return
        const base = positionFor(target)
        const reset = intro || base !== backend.base
        moveTo(base)
        fullDrop = reset
        distance = 1
        fall.duration = Math.round((reset ? 2 : 1) * 60000 / bpm)
        fall.restart()
    }
    NumberAnimation {
        id: fall
        target: lane
        property: "distance"
        to: 0
        paused: running && lane.suspended
    }
    Connections {
        target: backend
        function onNotePlayed(note: int) {
            if (!lane.waiting || lane.suspended) return
            if (note !== lane.target) {
                lane.errors++
                lane.wrong = note
                return
            }
            lane.wrong = -1
            lane.step++
            lane.advance(false)
        }
    }
    Repeater {
        model: backend.base === 24 ? 17 : 15
        Rectangle {
            required property int index
            width: 1
            height: lane.height
            x: index * lane.unit
            color: "#29333a"
        }
    }
    Repeater {
        model: 6
        delegate: Rectangle {
            id: bar
            required property int index
            readonly property int note: lane.sequence[lane.step+index] ?? -1
            readonly property var cap: lane.keyRow.itemAt(note-backend.base+(backend.base===24 ? 3 : 0))
            visible: cap !== null && note >= 21 && !lane.done
            width: cap ? Math.max(14,cap.width*(cap.dark ? 0.85 : 0.64)) : 0
            x: cap ? cap.x+(cap.width-width)/2 : 0
            height: Math.min(50,lane.stride-4)
            y: lane.line - height - index*lane.stride - lane.distance*(lane.fullDrop ? lane.line : lane.stride)
            radius: 4
            color: index === 0 && lane.waiting ? "#ffcf7a" : cap && cap.dark ? "#91bff8" : lane.accent
            Text {
                anchors.centerIn: parent
                text: lane.letters.charAt(bar.note-backend.base) || "♪"
                font.bold: true
                font.pixelSize: Math.min(18, bar.height-5,bar.width-4)
                color: "#11191e"
            }
        }
    }
    Rectangle {
        width: parent.width
        height: 3
        y: lane.line
        color: lane.waiting ? "#ffcf7a" : lane.accent
    }
    Text {
        visible: lane.done
        anchors.centerIn: parent
        width: parent.width-12
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("Complete!  %1 notes  ·  %2 mistakes").arg(lane.step).arg(lane.errors)
        color: lane.accent
        font.bold: true
        font.pixelSize: Math.min(24,lane.width/23)
        wrapMode: Text.Wrap
    }
}
