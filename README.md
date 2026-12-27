# Birbal

A serious amateur attempt at a chess engine.

**Version:** 03.00 · **Language:** C++

Open `play.html` in a browser to play.

<details>
<summary><b>Architecture</b></summary>

- **Board:** legal moves only, checked against known move counts
- **Search:** alpha-beta with pruning, move ordering and a memory of seen positions
- **Evaluation:** material, piece placement, mobility, pawns, king safety and threats, refined by a small neural network
- **Endgames:** a second small network takes over when seven or fewer pieces are left
- **Training:** the `training` folder has the code that plays and scores positions and trains the evaluation network on them
- **Browser play:** the same C++ engine compiled to WebAssembly

</details>

## Versioning

Versions are written `MM.mm`: the first two digits are major updates, the last two are minor fixes.

<details>
<summary><b>Version history</b></summary>

- **03.00:** a small neural network, trained only on Birbal's own judgement of positions, now works alongside the written evaluation and replaces many of its finer rules; simpler search; training code included; much faster
- **02.08** (~3360 elo)**:** trusts what it remembers about a position more and learns from more of its moves; slightly faster; fixes garbled replies, ignored commands and impossible en passant squares
- **02.07:** a much larger evaluation, trained on Birbal's own games, that places pieces by where both kings stand and knows more about pawns and closed positions; runs faster than before
- **02.06** (~3240 elo)**:** searches about a quarter faster; remembers replies that worked, looks deeper when one move clearly stands out, and has its search retuned for short and long thinking together
- **02.05** (~3200 elo)**:** a small neural network, trained on endgames, takes over when seven or fewer pieces are left; wins and holds far more of them, such as bishop and knight against a lone king
- **02.04** (~3190 elo)**:** learns where its own judgement is unreliable and searches those positions with more care; fixes mistakes in how it handled captures and checks; slightly faster
- **02.03** (~3180 elo)**:** judges attacks on the king better, especially checks and several attackers at once; searches about a quarter faster
- **02.02:** simplified engine by removing two rules that did not help; adds memory and time reserve settings; Birbal now paces its own thinking on the play page
- **02.01** (~3160 elo)**:** king safety, endgame judgement and parts of the search redesigned; fixes for draws, clocks and lone-minor endings; not tuned yet
- **02.00** (~3050 elo)**:** evaluation rebuilt and tuned on Birbal's own games; sharper, faster search; misses fewer mates and draws
- **01.01** (~2740 elo)**:** play page shows Birbal's top three lines and search depth, and can undo moves; search rules reworked
- **01.00:** (~2390 elo)**:** first real engine in C++, with its own search and evaluation, playable in the browser
- **00.00:** playable board, with Birbal choosing random legal moves

</details>

## License

[GPL-3.0](LICENSE)
