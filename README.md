# NeonTerm

NeonTerm is a serial terminal emulator for DOS, with support for Unicode.

You can find more information on its [website](https://luke8086.dev/neonterm).

<img src="https://luke8086.dev/neonterm/images/neonterm-t3200sx-tickrs-nobg.webp" width="300">

## Building

Install `dosbox-x` and run:

```bash
./tools/build.sh
```

## Testing

Install `socat` and run:

```bash
./tools/run.sh
```

## Attributions

- Terminal emulation in [src/vt.c](src/vt.c) has been derived from
  [st](https://st.suckless.org) (suckless simple terminal) and modified
  ([LICENSE](licenses/NEONTERM.TXT))

- Fonts in [vendor/terminus](vendor/terminus) have been obtained from the
  [Terminus Font](https://terminus-font.sourceforge.net)
  ([LICENSE](licenses/TERMINUS.TXT))

- Emoji in [vendor/mona](vendor/mona) have been extracted from the
  [Mona Font](https://github.com/MonadABXY/mona-font)
  ([LICENSE](licenses/MONA.TXT)),
  based on
  [Noto Emoji](https://github.com/googlefonts/noto-emoji)
  ([LICENSE](licenses/NOTOEMOJ.TXT))

- Fonts in [vendor/fixed](vendor/fixed) have been obtained from
  [ucs-fonts](https://www.cl.cam.ac.uk/~mgk25/ucs-fonts.html)
  (public domain)

- Fonts in [vendor/unifont](vendor/unifont) have been obtained from
  [GNU Unifont](https://unifoundry.com/unifont/) at version 15.1.05
  ([LICENSE](licenses/UNIFONT.TXT))

- Fonts in [vendor/cozette](vendor/cozette) have been obtained from
  [Cozette](https://github.com/the-moonwitch/Cozette) at version 1.30.0
  ([LICENSE](licenses/COZETTE.TXT))

- Solarized color theme in [NEONTERM.INI](NEONTERM.INI) has been obtained
  from [Solarized](https://github.com/altercation/solarized)
  ([LICENSE](licenses/THEMES.TXT))

- INI parser in [vendor/inih](vendor/inih) has been obtained from
  [inih](https://github.com/benhoyt/inih) at version r63
  ([LICENSE](licenses/INIH.TXT))

## License

Except where otherwise noted, NeonTerm is licensed under
the MIT license, see [licenses/NEONTERM.TXT](licenses/NEONTERM.TXT).
