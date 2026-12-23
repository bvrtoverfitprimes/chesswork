# Birbal

A serious amateur attempt at a chess engine.

**Version:** 02.00 · **Language:** C++

Open `play.html` in a browser to play (needs an internet connection).

Birbal uses a hand-crafted evaluation (HCE) and will evolve from there. The first target is 3190 Elo.

<details>
<summary><b>Architecture</b></summary>

- **Board:** legal moves only, checked against known move counts
- **Search:** alpha-beta with pruning, move ordering and a memory of seen positions
- **Evaluation:** material, piece placement, mobility, pawns, king safety and threats
- **Browser play:** the same C++ engine compiled to WebAssembly
- **Principle:** YAGNI. The simplest clean solution wins

</details>

## Versioning

Versions are written `MM.mm`: the first two digits are major updates, the last two are minor fixes.

<details>
<summary><b>Version history</b></summary>

- **02.00:** evaluation rebuilt and tuned on Birbal's own games; sharper, faster search; misses fewer mates and draws
- **01.01:** play page shows Birbal's top three lines and search depth, and can undo moves; search rules reworked
- **01.00:** first real engine in C++, with its own search and evaluation, playable in the browser
- **00.00:** playable board, with Birbal choosing random legal moves

</details>

## License

[GPL-3.0](LICENSE)
