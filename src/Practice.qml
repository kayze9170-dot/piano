import QtQuick
import "Scores.js" as Scores

Rectangle {
    id: lane
    objectName: "practice"
    color: "#141d23"
    clip: true
    required property var keyRow
    property int selection: 0
    property int previousBase: 48
    property int bpm: 96
    property bool suspended: false
    property var sequence: []
    property var shown: []
    property var targets: []
    property int nextIndex: 0
    property int hits: 0
    property int passed: 0
    property real beat: -4
    property real endBeat: 0
    readonly property bool done: beat >= endBeat
    readonly property var titles: [qsTr("Ural Mountains"), qsTr("Für Elise"), "Sweden",
        qsTr("C major"), qsTr("Ode to Joy"), qsTr("Twinkle, Twinkle"), qsTr("Black keys"), qsTr("My recording")]
    readonly property var details: [qsTr("TikTok · broken chords"), qsTr("Beethoven · opening"),
        qsTr("C418 · Minecraft · chords"), qsTr("Scale"), "L. van Beethoven", qsTr("Melody"),
        qsTr("Exercise"), qsTr("Last take")]
    readonly property var tempos: [100,72,70,82,90,88,76,60]
    readonly property real line: height-3
    readonly property real unit: width/(backend.base === 24 ? 17 : 15)
    readonly property real pixels: line/4
    readonly property color accent: "#80dfbd"

    function moveTo(base: int) {
        if (base !== backend.base) backend.shift((base-backend.base)/12)
    }
    function start(id: int) {
        if (!visible) previousBase = backend.base
        backend.panic()
        selection = id
        const notes = id === 7 ? Array.from(backend.lastTake, n => ({note:n.note, start:n.start, length:n.length})) : Scores.score(id)
        if (!notes.length) return
        const offset = notes[0].start
        let end = 0
        for (const n of notes) {
            n.start -= offset
            n.stop = n.start + n.length
            n.held = 0
            end = Math.max(end,n.stop)
        }
        sequence = notes
        shown = []
        targets = []
        nextIndex = 0
        passed = 0
        hits = 0
        beat = -4
        endBeat = end
        moveTo(48)
        fit(notes[0].note)
        visible = true
    }
    function exitLesson() {
        visible = false
        backend.panic()
        moveTo(previousBase)
        sequence = []
        shown = []
        targets = []
    }
    function fit(note: int) {
        if (note < backend.base || note > backend.base+24)
            moveTo(Math.max(24,Math.min(84,Math.floor(note/12)*12)))
    }
    function advance(delta: real) {
        const old = beat
        beat = Math.min(endBeat,beat+delta)
        const upcoming = []
        const active = []
        const pressed = backend.notes
        while (nextIndex < sequence.length && sequence[nextIndex].start <= beat+4)
            shown.push(sequence[nextIndex++])
        for (const n of shown) {
            const overlap = Math.min(beat,n.stop) - Math.max(old,n.start)
            if (overlap > 0 && pressed.includes(String(n.note))) n.held += overlap
            if (n.stop <= beat) {
                ++passed
                if (n.held >= n.length*0.6) ++hits
            } else {
                upcoming.push(n)
                if (n.start <= beat) active.push(n.note)
            }
        }
        if (upcoming.length && selection === 7) fit(upcoming[0].note)
        if (active.length !== targets.length || active.some((n,i)=>n !== targets[i])) targets = active
        if (upcoming.length !== shown.length || bars.count !== upcoming.length) shown = upcoming
    }
    FrameAnimation {
        running: lane.visible && !lane.done && !lane.suspended
        onTriggered: lane.advance(frameTime*lane.bpm/60)
    }
    Repeater {
        model: backend.base === 24 ? 17 : 15
        Rectangle {
            required property int index
            width: 1
            height: lane.height
            x: index*lane.unit
            color: "#29333a"
        }
    }
    Repeater {
        model: 4
        Rectangle {
            required property int index
            width: lane.width
            height: 1
            y: (index+lane.beat-Math.floor(lane.beat))*lane.pixels
            color: "#273139"
        }
    }
    Repeater {
        id: bars
        model: lane.shown
        delegate: Rectangle {
            id: bar
            required property var modelData
            readonly property int note: modelData.note
            readonly property var cap: lane.keyRow.itemAt(note-backend.base+(backend.base===24 ? 3 : 0))
            readonly property bool current: modelData.start <= lane.beat
            visible: cap !== null && !lane.done
            width: cap ? cap.width*(cap.dark ? 0.8 : 0.58) : 0
            x: cap ? cap.x+(cap.width-width)/2 : 0
            height: modelData.length*lane.pixels
            y: lane.line - (modelData.stop-lane.beat)*lane.pixels
            radius: Math.min(height/2,4)
            color: current ? (cap && cap.playing ? "#66eca8" : "#ffd080") : cap && cap.dark ? "#91bff8" : lane.accent
        }
    }
    Rectangle {
        width: parent.width
        height: 3
        y: lane.line
        color: lane.targets.length ? "#ffcf7a" : lane.accent
    }
    Text {
        visible: lane.done
        anchors.centerIn: parent
        width: parent.width-12
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("Notes held: %1 / %2").arg(lane.hits).arg(lane.sequence.length)
        color: lane.accent
        font.bold: true
        font.pixelSize: Math.min(24,lane.width/23)
    }
}
