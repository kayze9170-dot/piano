.pragma library

// Times are quarter-note beats. A group of pitches shares one attack.
function score(id) {
    const notes = []
    let beat = 0
    function play(pitch, beats, gate = 0.91) {
        for (const note of Array.isArray(pitch) ? pitch : [pitch])
            if (note) notes.push({note: note, start: beat, length: beats * gate})
        beat += beats
    }
    function line(pitches, beats = 1) {
        for (const n of pitches) play(n, beats)
    }
    function broken(chord, pattern, beats) {
        for (const i of pattern) play(chord[i], beats)
    }
    switch(id) {
    case 0: {
        // A#m7, D#m, F#, Bmaj7. First broken chords, then sustained pairs.
        const ural = [[58,61,65,68], [51,58,63,66], [54,58,61,66], [59,63,66,70]]
        for (const chord of ural) broken(chord, [0,1,2,3,2,1,2,1], 0.5)
        for (const chord of ural) {
            play([chord[0],chord[2]], 1.5)
            play(chord[1], 0.5)
            play([chord[1],chord[3]], 2)
        }
        break
    }
    case 1:
        // Opening theme in A minor, octave-reduced for a two-octave keyboard.
        for (let repeat = 0; repeat < 2; ++repeat) {
            line([64,63,64,63,64,59,62,60], 0.5)
            play(57, 1.5)
            line([48,52,57],0.5)
            play(59,1.5)
            line([52,56,59],0.5)
            play(60,1.5)
            line([52,64,63,64,63,64,59,62,60],0.5)
            play(57,1.5)
            line([48,52,57],0.5)
            play(59,1.5)
            line([52,60,59],0.5)
            play(57,repeat ? 3 : 2)
        }
        break
    case 2: {
        // Sweden: reduced voicings, followed by a broken-chord variation.
        const sweden = [[52,55,59,62],[54,57,61,64],[55,57,62,66],[59,62,66,69],
                        [57,61,66,69],[55,59,61,66],[50,57,61,64]]
        for (const chord of sweden) {
            play([chord[0],chord[2]],2)
            play([chord[1],chord[3]],2)
        }
        for (const chord of sweden) {
            broken(chord,[0,2,1,3],0.5)
            play([chord[0],chord[2]],2)
        }
        break
    }
    case 3:
        line([60,62,64,65,67,69,71])
        play(72,2)
        line([71,69,67,65,64,62])
        play(60,2)
        break
    case 4:
        for (let i=0;i<2;i++) {
            line([64,64,65,67,67,65,64,62,60,60,62,64])
            play(i ? 62 : 64,1.5)
            play(i ? 60 : 62,0.5)
            play(i ? 60 : 62,2)
        }
        break
    case 5:
        for (const n of [60,65,67,67,60,65]) {
            if (n===60) line([60,60,67,67,69,69])
            else if (n===65) line([65,65,64,64,62,62])
            else line([67,67,65,65,64,64])
            play(n===60 ? 67 : n===65 ? 60 : 62,2)
        }
        break
    case 6:
        line([49,51,54,56,58,61,63,66,68,70,68,66,63,61,58,56,54,51,49])
        break
    case 8: // Mary Had a Little Lamb
        line([64,62,60,62,64,64])
        play(64,2)
        line([62,62])
        play(62,2)
        line([64,67])
        play(67,2)
        line([64,62,60,62,64,64,64,64,62,62,64,62])
        play(60,2)
        break
    case 9: // Frère Jacques
        line([60,62,64,60,60,62,64,60,64,65])
        play(67,2)
        line([64,65])
        play(67,2)
        for (let repeat = 0; repeat < 2; ++repeat) {
            line([67,69,67,65],0.5)
            line([64,60])
        }
        line([60,55])
        play(60,2)
        line([60,55])
        play(60,2)
        break
    case 10: // Star Shopping: a slow single-note arpeggio over Gmaj7, Bm, A and D.
        for (let repeat = 0; repeat < 2; ++repeat) {
            for (const chord of [[55,59,66],[59,62,66],[57,61,64],[62,66,69]])
                broken(chord,[0,1,2,1],1)
        }
        break
    case 11: // Come As You Are: intro figure in E, with a simplified pulse.
        for (let repeat = 0; repeat < 2; ++repeat)
            line([52,52,53,54,57,54,57,54,54,53,52,55,52,55,52,53],0.5)
        break
    case 12: // Smells Like Teen Spirit: play only the roots of the four power chords.
        for (let repeat = 0; repeat < 2; ++repeat) {
            for (const root of [53,58,56,61]) {
                play(root,1)
                line([root,root],0.5)
            }
        }
        break
    case 13: // Hot Cross Buns
        for (let i = 0; i < 2; ++i) {
            line([64,62])
            play(60,2)
        }
        line([60,60,60,60,62,62,62,62],0.5)
        line([64,62])
        play(60,2)
        break
    case 14: // Jingle Bells, chorus
        for (let verse = 0; verse < 2; ++verse) {
            for (let i = 0; i < 2; ++i) {
                line([64,64])
                play(64,2)
            }
            line([64,67,60,62])
            play(64,4)
            line([65,65,65,65,65,64,64,64])
            if (verse === 0) {
                line([64,62,62,64])
                play(62,2)
                play(67,2)
            } else {
                line([67,67,65,62])
                play(60,4)
            }
        }
        break
    case 15: // London Bridge
        for (let verse = 0; verse < 2; ++verse) {
            play(67,1.5)
            play(69,0.5)
            line([67,65,64,65])
            play(67,2)
            if (verse === 0) {
                line([62,64])
                play(65,2)
                line([64,65])
                play(67,2)
            } else {
                play(62,2)
                play(67,2)
                play(64,2)
                play(60,2)
            }
        }
        break
    case 16: // Row, Row, Row Your Boat
        line([60,60],1.5)
        play(60,1)
        play(62,0.5)
        play(64,1.5)
        for (const n of [64,65]) {
            play(n,1)
            play(n,0.5)
        }
        play(67,3)
        for (const n of [72,67,64,60]) line([n,n,n],0.5)
        line([67,65,64,62],0.75)
        play(60,3)
        break
    }
    return notes
}
