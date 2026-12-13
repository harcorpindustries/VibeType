# Practice

The **Practice** page teaches you chords a few at a time.

![Practice page](../images/practice.png)

- The word to type is shown large, with its keys below it and highlighted on the
  keyboard. Keys you are currently holding are shown in light blue.
- **Finger guide.** Each key of the chord is coloured by the finger that presses
  it, with the finger's name on the key: pink for the pinky, amber for the ring
  finger, green for the middle finger, blue for the index finger and teal for
  the thumb. Every other key has a thin strip in the colour of its usual finger.
  In normal typing one finger covers several keys (E, D and C are all the middle
  finger), but a chord holds its keys at the same time, so the guide gives keys
  that would share a finger to a free neighbour on the same hand. If a chord
  still needs one finger for two keys, the page says so. Turn the guide off with
  the **Fingers** switch at the top of the page (`finger_guide = false` in the
  chord file).
- Your chords are grouped into **lessons of five**, in the order of your chord
  file. A chord you have never tried is marked **New chord**.
- The switch at the top of the page picks how you practise:
  - **Review** mixes every chord you have reached. Chords you get wrong come back
    sooner (spaced repetition); chords you know well come back less often. Once
    every chord in play is familiar (two correct in a row), the next five come in.
  - **Lesson** practises one lesson: each of its five chords three times, shuffled
    (15 prompts). Use the arrows beside the lesson's name to go back or forward a
    lesson.
- At the end of a lesson you get up to three stars:
  - one for finishing;
  - two for 90% right or better, which **passes** the lesson and opens the next one;
  - three for 90% right and under 800 ms per chord on average.

  The results also show your accuracy, average time and slowest chord, and under
  **To work on** up to three chords you missed or were slow on, with what went
  wrong: keys pressed apart, wrong keys, or slow. Press **Tab** to repeat the
  lesson, **D** to **drill** the chords to work on, **Enter** for the next lesson,
  or **Esc** to go back to review. Only your best result is kept, so repeating
  never costs you anything.

  ![Lesson results](../images/lesson-results.png)
- A **drill** is a short round of just the chords you missed: each three times,
  shuffled. It does not change your lesson stars. In review, **Drill mistakes**
  (at the top of the page, or in search) drills the chords you have missed most
  lately. A chord counts as missed until you have answered it cleanly a few times,
  and this is saved with the rest of your progress.
- **All lessons** shows every lesson with its words, your stars and your best
  result. Passed lessons have a tick, and the next one to do is underlined. Click
  any lesson to start it, including ones you have not reached yet: going ahead
  adds its chords to review too.

  ![All lessons](../images/practice-lessons.png)
- The progress bar shows how far through the lesson (or through all your chords,
  in review) you are. Your progress is saved, so you can stop at any time.
- Search (**Cmd+K** / **Ctrl+K**) also has **Next lesson**, **Repeat lesson**,
  **Review all**, and **Practice lesson N** (type its number or one of its words).
- **When you miss, the page says why**, and marks the keys on the keyboard for a
  moment:
  - **Another chord fired:** *That chord types "they": you added Y, missed ;*. Keys
    you should not have pressed get a red ring; keys you left out, a pulsing white one.
  - **Keys pressed apart:** *Too far apart: H came 140 ms after T (needs under
    50 ms)*. The late key gets a pulsing white ring. The limit is your `window_ms` (or the
    chord's own). If the keys were close enough but let go too soon, it says to hold
    them together a moment longer.
  - **Right, but slow:** a chord that takes more than twice your average (and
    over 0.9 s) shows its time in amber, and counts as one to work on.

  ![A miss explained](../images/practice-miss.png)

Your chords are switched off while the window has focus on this page, so practising
never types into other apps. They come back as soon as you leave the page.

## See also

- [How chords work](../explanation/how-chords-work.md)
