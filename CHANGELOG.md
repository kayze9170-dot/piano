# Changelog

## 1.4.3

- The GitHub repository is now `kayze9170-dot/keyfable`. The README links to releases at the new address.

## 1.4.2

- The portable Windows and Linux release uses the Keyfable name. Start `Keyfable.exe` on Windows or `keyfable` on Linux.
- Includes the 1.4.1 interface update and carries over your selected instrument from Piano.

## 1.4.1

### Keyfable

- Piano is now Keyfable. Launch it with `keyfable` on Linux or `Keyfable.exe` on Windows.
- Your selected instrument carries over. New WAV and MP4 recordings go into the Keyfable folder. Earlier recordings stay in the Piano folder.

### Interface

- The main screen gives Lessons a prominent button and groups the octave and tempo controls. The WAV and MP4 buttons highlight while recording.
- Lessons show the piece title on its own line and give falling notes more room in compact windows.

## 1.3.0

### Piano sounds

- Choose from five sounds. The original Yamaha C5 is joined by Felt piano, Bright grand, Electric piano with tremolo, and Bell piano.
- Press F6 and use the arrow keys to switch sounds while playing. Press Enter to close the list. Notes already ringing keep their original sound.
- Piano remembers your choice across sessions and uses it for free play, lessons, previews, and WAV and MP4 recordings.

### Sustain

- Press Shift+Space to toggle sustain hands-free. Hold Space for temporary sustain.
- Switching windows now releases pressed keys and keeps sustain enabled if you turned it on with Shift+Space or the Sustain button.

## 1.2.0

### Learning mode

- Open the lesson library with F3 and follow a continuous piano roll with falling notes, keyboard hints, and chord highlighting.
- Choose from 16 built-in exercises, adjust the tempo, and listen to a demonstration before practicing.
- Use continuous practice to train timing and note duration, or Wait mode to pause the roll until the right notes have been played.
- Practice your latest recording, preserving timing, chords, and the full recorded keyboard range.
- Import local standard MIDI files (`.mid` or `.midi`, formats 0 and 1 with musical time division). Imported pieces support both practice modes and listening. Percussion and notes outside the piano range are ignored.
- Imported lessons and the latest recording's practice data are available for the current session only. WAV and MP4 recording files are retained on disk.

### Improvements

- Keyboard hints remain visible during lessons, including when the typing range moves across a wide piece.
- Repeated notes require a fresh key press, and simultaneous notes can be practiced as chords.
- Updated English, Russian, Danish, and Arabic interface strings.
- Guarded key and grid counts against transient invalid ranges while switching lessons.

Piano remains offline and requires no account. Existing WAV and MP4 recordings do not need migration.

## 1.0.0

- Initial portable Windows and Linux release with an offline grand piano, keyboard and mouse input, metronome, sustain, and WAV/MP4 recording.
