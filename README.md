# Sky Shriek

A shouting game for the M5Stack **CardputerZero**. Your voice flies the bird:
shout and it climbs, hush and it glides down.

![Screenshot](docs/screenshot.png)

Fly through the gap between each storm cloud and tower to collect its star.
Bumping into one makes the bird dizzy and loses that star, and nothing else:
every flight reaches the finish flag, and every flight earns at least one big
star. A round lasts about half a minute. There are six levels; the gaps get
narrower and the bird gets faster.

The bar on the left shows how loud the game hears you. Above the white line
the bird climbs; below it, the bird sinks.

## The first time

The game first listens to the room ("SHHH...") and then to the player's
loudest roar ("ROAR!"). After that, "quiet" and "loud" mean *this* player in
*this* room, so the game does not need real screaming: a firm voice already
reaches most of the way up. Press `M` on the title screen to do it again for
another child or a noisier room.

The game remembers this in its save file, and checks it every time it
starts: the title screen listens to the room for about two seconds. If the
quiet room alone would now fly the bird, if the room is far quieter than
when it was tuned (the microphone may have been turned down), or if the game
is hearing a different microphone, it shows "THE MIC SOUNDS NEW" and listens
to the quiet room and the roar again before the next flight. The stars are
kept. Pressing `Enter` straight away just waits for the check to finish.

If the roar can't be told apart from the room ("TOO QUIET"), `Space` flies
with the keys instead, so the game can never get stuck on that screen.

## Keys

| Screen | Keys |
|--------|------|
| Title | `Enter` play, `,` `/` (or arrows) choose a level, `M` microphone, `Esc` quit |
| Flying | any key is a shout (so the game works with no microphone), `Esc` stop |
| Finish | `Enter` next level, `R` again, `Esc` title |
| Microphone | `Enter` set quiet and roar, `R` record 5 seconds, `Esc` back |

The game makes no sound of its own, so the speaker cannot fly the bird.

## Build and install

On the CardputerZero:

    make
    ./skyshriek              # try it from a terminal
    sudo make install        # put it in the launcher's main menu, with its icon

After `sudo make install`, Sky Shriek appears in the main menu like any other
app, so there is no need to go through the terminal again. `sudo make
uninstall` takes it out.

It needs only a C compiler and `arecord` (from `alsa-utils`, part of the
stock system). The game reads the microphone by running `arecord` and taking
its output down a pipe.

On a PC or Mac, `make sdl` builds a windowed preview that uses the computer's
microphone (needs SDL2). `make test` runs the loudness and flight-rule tests.

## Publishing to the CardputerZero app store

The store listing is in `app-builder.json` (its `store` section), with the
icon and screenshots in `store/`. `python3 assets/make_icon.py` redraws both
icons.

Build the package on the CardputerZero itself, so the program inside is made
for its processor:

    make deb                 # makes build/skyshriek_VERSION_arm64.deb

Then publish it with M5Stack's `czdev` tool, from this folder:

    git clone https://github.com/CardputerZero/CardputerZero-AppBuilder ~/AppBuilder
    ~/AppBuilder/czdev login     # once: shows a code to enter on github.com
    ~/AppBuilder/czdev publish   # checks the package and opens a pull request

`czdev publish` prints a link to a pull request. For a first release, the
store's maintainers want a short video of the game running on a real device,
posted as a comment on that pull request; they merge it after watching.

For a new version, raise `version` in `app-builder.json` and `VERSION` in the
Makefile together, then `make deb` and `czdev publish` again. Updates are
merged automatically once the checks pass.

## If the microphone does not work

Press `M`. The top line says which sound device the game is listening on, and
the bar should move when you speak.

- **"NO MICROPHONE"**: look at `/tmp/skyshriek-mic.log` for what `arecord`
  said. Check that `arecord -l` lists a capture device.
- **The wrong device**: set `SKYSHRIEK_MIC` to the right one, for example
  `SKYSHRIEK_MIC=plughw:1,0 ./skyshriek`. Otherwise the game tries `default`
  and then the first four sound cards.
- **The bar barely moves**: the capture volume may be low or muted. Open
  `alsamixer`, press `F4` for capture, and raise it.
- **The bird climbs by itself, or needs shouting**: the saved tuning no
  longer fits. The game normally notices and asks again; press `M` and
  `Enter` to do it by hand, or delete `~/.skyshriek_save` (this also clears
  the stars).
- **"TOO LOUD FOR THE MIC"** shows often: lower the capture volume a little
  in `alsamixer`, or hold the device further away.

`R` on the microphone screen saves five seconds of what the game hears to
`~/skyshriek-NN.wav` (16 kHz mono), which is useful for tuning the game to a
real voice.

## Other settings

| Variable | Meaning |
|----------|---------|
| `SKYSHRIEK_MIC` | ALSA capture device |
| `SKYSHRIEK_FB` | framebuffer device (default: the LCD) |
| `SKYSHRIEK_KBD` | keyboard event device (default: every keyboard found) |
| `SKYSHRIEK_SAVE` | save file (default `~/.skyshriek_save`) |
| `SKYSHRIEK_SCALE` | window zoom in the desktop preview (default 3) |

## How the code is laid out

| File | What it holds |
|------|---------------|
| `src/mic.c` | samples in, loudness from 0 to 1 out |
| `src/game.c` | the flight rules, with no drawing and no microphone |
| `src/app.c` | screens, drawing, the save file |
| `src/plat_fb.c` | CardputerZero: framebuffer, keyboard, `arecord` |
| `src/plat_sdl.c` | desktop preview |
| `src/plat_headless.c` | scripted keys and a pretend voice, for screenshots |
| `app-builder.json`, `store/` | the app store listing |
