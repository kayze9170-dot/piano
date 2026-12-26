import QtQuick
import "Scores.js" as Scores

Rectangle {
    id: lane
    objectName: "practice"
    color: "#141d23"
    clip: true
    required property var keyRow
    required property int firstKey
    required property int whiteKeys
    readonly property int recordingId: 7
    readonly property var lessonOrder: [8,9,3,4,5,10,11,12,0,1,2,6,13,14,15,16]
    readonly property int firstMidiId: titles.length
    property var midiSongs: []
    property int selection: lessonOrder[0]
    property int previousBase: 48
    property int displayBase: 48
    property int displayEnd: 72
    property int bpm: 96
    property bool suspended: false
    property bool waitMode: false
    property bool listening: false
    readonly property bool guided: waitMode && !listening
    property int waitIndex: 0
    readonly property bool waiting: guided && waitIndex < sequence.length && sequence[waitIndex].start <= beat
    property var sequence: []
    property var shown: []
    property var targets: []
    property var matched: []
    property int nextIndex: 0
    property int hits: 0
    property int passed: 0
    property real beat: -4
    property real endBeat: 0
    readonly property bool done: beat >= endBeat
    readonly property var titles: [qsTr("Ural Mountains"), qsTr("Für Elise"), "Sweden",
        qsTr("C major"), qsTr("Ode to Joy"), qsTr("Twinkle, Twinkle"), qsTr("Black keys"), qsTr("My recording"),
        qsTr("Mary Had a Little Lamb"), qsTr("Frère Jacques"), "Star Shopping", "Come As You Are", "Smells Like Teen Spirit",
        qsTr("Hot Cross Buns"), qsTr("Jingle Bells"), qsTr("London Bridge"), qsTr("Row, Row, Row Your Boat")]
    readonly property var details: [qsTr("TikTok · broken chords"), qsTr("Beethoven · opening"),
        qsTr("C418 · Minecraft · chords"), qsTr("Scale"), "L. van Beethoven", qsTr("Melody"),
        qsTr("Exercise"), qsTr("Last take"), qsTr("Four white keys"), qsTr("Easy melody"),
        qsTr("Lil Peep · easy arpeggio"), qsTr("Nirvana · easy riff"), qsTr("Nirvana · single notes"),
        qsTr("Three white keys"), qsTr("Easy melody"), qsTr("Easy melody"), qsTr("Easy melody")]
    readonly property var tempos: [100,72,70,82,90,88,76,60,60,66,64,66,64,60,76,72,66]
    readonly property real line: height-3
    readonly property real unit: width/whiteKeys
    readonly property real pixels: line/4
    property color accent: "#80dfbd"
    property color gridColor: "#29333a"

    function titleFor(id) {
        return id < firstMidiId ? titles[id] : midiSongs[id-firstMidiId].title
    }
    function detailFor(id) {
        return id < firstMidiId ? details[id] : "MIDI"
    }
    function tempoFor(id) {
        return id < firstMidiId ? tempos[id] : midiSongs[id-firstMidiId].bpm
    }
    function moveTo(base: int) {
        if (base !== backend.base) backend.shift((base-backend.base)/12)
    }
    function start(id, preview) {
        const recorded = id === recordingId
        const imported = id >= firstMidiId
        const sourceNotes = recorded ? backend.lastTake : imported ? midiSongs[id-firstMidiId].notes : Scores.score(id)
        const notes = Array.from(sourceNotes, n => ({note:n.note, start:n.start, length:n.length}))
        if (!notes.length) return
        if (!visible) previousBase = backend.base
        backend.panic()
        listening = !!preview
        selection = id
        const offset = notes[0].start
        let end = 0
        let low = notes[0].note
        let high = low
        let source = -2 // -1 belongs to the mouse, positive IDs to the keyboard.
        for (const n of notes) {
            n.source = source--
            n.start -= offset
            n.stop = n.start + n.length
            n.held = 0
            n.attacked = false
            low = Math.min(low,n.note)
            high = Math.max(high,n.note)
            end = Math.max(end,n.stop)
        }
        sequence = notes
        shown = []
        targets = []
        matched = []
        nextIndex = 0
        waitIndex = 0
        passed = 0
        hits = 0
        beat = listening ? 0 : -4
        endBeat = end
        const lowestBase = Math.max(24,Math.ceil((high-24)/12)*12)
        const highestBase = Math.min(84,Math.max(24,Math.floor(low/12)*12))
        displayBase = recorded || imported ? Math.min(highestBase,Math.max(48,lowestBase)) : 48
        displayEnd = Math.max(displayBase+24,Math.ceil(high/12)*12)
        const openingBase = Math.floor(notes[0].note/12)*12
        moveTo(Math.max(displayBase,Math.min(displayEnd-24,openingBase)))
        visible = true
        if (listening && !suspended) advance(0)
    }
    function exitLesson() {
        visible = false
        listening = false
        backend.panic()
        moveTo(previousBase)
        sequence = []
        shown = []
        targets = []
        matched = []
    }
    function attack(note: int) {
        if (!visible || done || suspended || listening) return
        if (waitMode) {
            if (!waiting) return
            const start = sequence[waitIndex].start
            for (let i = waitIndex; i < sequence.length && sequence[i].start === start; ++i) {
                const n = sequence[i]
                if (n.note !== note || n.attacked) continue
                n.attacked = true
                while (waitIndex < sequence.length && sequence[waitIndex].attacked)
                    ++waitIndex
                advance(0)
                break
            }
            return
        }

        // Match each attack once. Use the nearest start if two windows overlap.
        let match = null
        for (const n of shown) {
            if (n.note !== note || n.attacked || beat < n.start-0.15 || beat >= n.stop)
                continue
            if (beat-n.start > Math.min(0.25,n.length*0.4))
                continue
            if (!match || Math.abs(beat-n.start) < Math.abs(beat-match.start))
                match = n
        }
        if (match) match.attacked = true
    }
    onSuspendedChanged: {
        if (!listening || done) return
        if (suspended) {
            for (const n of shown) {
                if (n.sounding) backend.release(n.source)
                n.sounding = false
            }
        } else {
            advance(0)
        }
    }
    function advance(delta: real) {
        const old = beat
        const limit = guided && waitIndex < sequence.length ? sequence[waitIndex].start : endBeat
        beat = Math.min(limit,beat+delta)
        const upcoming = []
        const active = []
        const played = []
        const pressed = backend.notes
        while (nextIndex < sequence.length && sequence[nextIndex].start <= beat+4)
            shown.push(sequence[nextIndex++])
        for (const n of shown) {
            if (listening && n.start <= beat && !n.sounding) {
                backend.press(n.source,n.note)
                n.sounding = true
            }
            const overlap = Math.min(beat,n.stop) - Math.max(old,n.start)
            if (n.attacked && overlap > 0 && pressed.includes(String(n.note))) n.held += overlap
            if (n.stop <= beat) {
                if (n.sounding) backend.release(n.source)
                ++passed
                if (n.attacked && (waitMode || n.held >= n.length*0.6)) ++hits
            } else {
                upcoming.push(n)
                if (n.start <= beat) {
                    active.push(n.note)
                    if (listening || (n.attacked && (waitMode || pressed.includes(String(n.note)))))
                        played.push(n.note)
                }
            }
        }
        if (active.length !== targets.length || active.some((n,i)=>n !== targets[i])) targets = active
        if (played.length !== matched.length || played.some((n,i)=>n !== matched[i])) matched = played
        if (upcoming.length !== shown.length || bars.count !== upcoming.length) shown = upcoming
    }
    Connections {
        target: backend
        function onNoteAttacked(note) { lane.attack(note) }
    }
    FrameAnimation {
        running: lane.visible && !lane.done && !lane.suspended && !lane.waiting
        onTriggered: lane.advance(frameTime*lane.bpm/60)
    }
    Repeater {
        model: lane.whiteKeys
        Rectangle {
            required property int index
            width: 1
            height: lane.height
            x: index*lane.unit
            color: lane.gridColor
        }
    }
    Repeater {
        model: 4
        Rectangle {
            required property int index
            width: lane.width
            height: 1
            y: (index+lane.beat-Math.floor(lane.beat))*lane.pixels
            color: lane.gridColor
        }
    }
    Repeater {
        id: bars
        model: lane.shown
        delegate: Rectangle {
            id: bar
            required property var modelData
            readonly property int note: modelData.note
            readonly property var cap: lane.keyRow.itemAt(note-lane.firstKey)
            readonly property bool current: modelData.start <= lane.beat
            visible: cap !== null && !lane.done
            width: cap ? cap.width*(cap.dark ? 0.8 : 0.58) : 0
            x: cap ? cap.x+(cap.width-width)/2 : 0
            height: Math.max(12,modelData.length*lane.pixels)
            y: lane.line - (modelData.start-lane.beat)*lane.pixels - height
            Text {
                objectName: "barHint" + bar.note
                anchors.horizontalCenter: parent.horizontalCenter
                y: Math.max(0, Math.min((bar.height-height)/2, lane.line-bar.y-height))
                text: bar.cap ? bar.cap.hint : ""
                color: "#102127"
                font.bold: true
                font.pixelSize: Math.max(7,Math.min(17,bar.width*0.78,bar.height*0.8))
            }
            radius: Math.min(height/2,4)
            color: current ? (lane.matched.includes(note) ? "#66eca8" : "#ffd080") : cap && cap.dark ? "#91bff8" : "#80dfbd"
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
        text: lane.listening ? qsTr("Enter to practice") : (lane.waitMode ? qsTr("Notes played: %1 / %2") : qsTr("Notes held: %1 / %2")).arg(lane.hits).arg(lane.sequence.length)
        color: lane.accent
        font.bold: true
        font.pixelSize: Math.min(24,lane.width/23)
    }
}
