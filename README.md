<p align="center">
  <img src="assets/logo.svg" alt="Birbal" width="260">
</p>

<h1 align="center">Birbal</h1>

<p align="center">
  <i>"If you don't believe me, have it measured."</i>
  <br>
  — Birbal, c. 16th century
</p>

<br>
Birbal is an open-source UCI chess engine written in C++. A serious amateur effort in computer chess combining custom search algorithms, NNUE-based evaluation, and experimental optimizations in pursuit of learning something new.   

<br> 
  <br>

Birbal runs as a standalone engine in any UCI-compatible chess GUI. It also runs in the browser through WebAssembly.

**Version: 04.02** · [Development history](#development) · [Build from source](#building)

![Estimated Elo progression of Birbal](assets/elo.svg)

Ratings are from local measurement and estimation.

## Using Birbal

[Build Birbal from source](#building) and load it as a UCI engine in your preferred chess GUI.

All neural networks are embedded in the executable, so there are no separate weight files to install.

To play in the browser, download the repository and open [web/play.html](web/play.html). The web version uses the same C++ engine compiled to WebAssembly.

Birbal currently searches on one thread. The available UCI options are:

| Option | Default | Range | Description |
| --- | ---: | --- | --- |
| Hash | 32 | 1–16384 | Transposition table size in MB |
| Threads | 1 | 1 | Number of search threads |
| Move Overhead | 30 | 0–5000 | Time reserved per move in milliseconds |

The engine also accepts the non-standard commands `eval`, `perft <depth>` and `bench`.

## Engine design

Birbal uses an alpha-beta search with move ordering, pruning, extensions and a transposition table. Its legal move generator is tested against known perft counts.

Evaluation is split into two parts:

- With more than seven pieces on the board, a large NNUE evaluates the position. It has a width of 768 for each side, king-dependent weights and bucketing by piece count.
- With seven or fewer pieces, a separate endgame network takes over. It sorts positions into 51 types of endgame and estimates the chances of a win, draw or loss.

The larger network has three outputs: a position score and two estimates of how much that score could be too high or too low. The latter two are called *doubt*, but the search does not currently use them anymore. It works out its own doubt instead, by remembering how far the evaluation of a position was from what the search found there, and it prunes less where that gap was large. Whether the added complexity is worthwhile remains an ongoing area of testing.

The main network is trained on a mixture of self-generated data and open datasets containing positions evaluated by stronger engines. The self-generated data includes both positions reached in actual games, positions it lost at before, and positions encountered during search. The distinction turned out to be quite important during training. The endgame network is trained separately, on endgames with known exact results and on positions evaluated by a stronger engine.

## Building

Building from source requires a compiler with support for `#embed`, such as GCC 15 or later, and Make.

```sh
git clone https://github.com/bvrtoverfitprimes/chesswork.git
cd chesswork
make
```

To target a particular processor or build the web version:

| Command | Purpose |
| --- | --- |
| `make` | Build for the local processor |
| `make ARCH=avx2` | Build for x86-64 with AVX2 |
| `make ARCH=x86-64` | Build for baseline x86-64 |
| `make test` | Run move generation tests |
| `make web` | Build the WebAssembly version (requires Emscripten) |

On Windows using MinGW, substitute `mingw32-make` for `make`.

For a quick sanity check, run the engine with the `bench` argument:

```sh
./birbal bench
```

The expected node count is `301417`. On Windows, use `birbal.exe bench` instead. Perft tests and the benchmark check engine behavior; playing strength is assessed separately through engine matches.

The repository contains the following directories:

| Directory | Contents |
| --- | --- |
| [src/](src/) | Engine source |
| [networks/](networks/) | Neural network weights |
| [web/](web/) | Browser interface and WebAssembly build |
| [training/](training/) | Training code for an earlier, smaller network (does not build with the current source) |
| [tests/](tests/) | Move generation tests |
| [assets/](assets/) | README assets |

## Development (author's note)

Most of Birbal's early development was spent on hand-crafted evaluation (HCE). I wanted to understand how classical engines became so strong before trying a neural network. Getting the endgames right was a particularly interesting problem, but after adding a dedicated endgame network, the bigger limitation turned out to be the middlegame. Tuning the evaluation through self-play and evolutionary methods helped, although the gains became increasingly small.

I initially avoided replacing the entire evaluation with NNUE. In 03.00, a small network trained on Birbal's own evaluations took over some of the finer details while the larger hand-crafted features remained. That made the engine both faster and stronger. I also began experimenting with uncertainty-aware evaluation and search; the early doubt experiments showed a gain of around 15 Elo, although that was close to the noise in the results.

By the time 03.00 was playing at roughly 3300 Elo, the small network was running out of capacity. Doubling its training data improved its measured accuracy by only around 2%. Increasing its width yielded a promising early gain of around 50 Elo, at the expense of speed, so I decided to try a substantially larger network instead.

<details>
<summary>Training 04.02</summary>

No network was trained for this one, and the search no longer uses the doubt outputs of the main network. Both networks are the same as in 04.01, and all of the work went into the search.

I rewrote the search from the ground up instead of adding more to the old one. After that I tested 18 more ideas on top of it. However, almost all of them did nothing (unluckily so), and only one stayed.

Then came the tuning. I changed 75 numbers in the search a little at a time, using about 3,200 pairs of games with both short and long thinking times. This is slow and not very exciting, but guessed numbers turned out to be a lot weaker than tuned ones.

</details>

<details>
<summary>Training 04.01</summary>

For this one I left the main network alone and worked on the endgame and the search.

The old endgame part was the last piece of hand-crafted evaluation left in Birbal, so I replaced it with a new network. The first few versions were no better than what was already there, and one of them started overfitting after only two passes over the data. More data and fewer passes fixed that. The final one was trained on around 60 million positions and gained around 16 Elo. I also tried using it with up to ten pieces on the board. It judged those positions more accurately than the main network, but it did not play them any better, so it stays at seven.

For the search I tried around 45 ideas and kept eight. Most of them did nothing, and a few that sounded good were clearly bad.

Together this gained around 30 Elo over 04.00 in fast games and around 19 in longer ones. That is only Birbal against its own older version. After games against other engines, I put 04.01 at around 3460 Elo.

</details>

<details>
<summary>Training 04.00</summary>

The plan was originally to train the network exclusively on Birbal's own games and evaluations. The problem was not building the network so much as generating enough data for it. What started as one PC eventually became a small collection of machines: a desktop, a laptop, a Chromebook (yes, really), and a headless mini PC. The mini PC ended up producing around half of the games. In the end about half of the positions Birbal trained on were its own, and the rest came from open Leela and Lichess data that was already evaluated.

Shorter search times during self-play allowed me to roughly double the rate of game generation without a noticeable loss in the resulting network's quality. Initializing a larger network from the smaller one rather than starting over also improved measured accuracy by about 2%.

The first full NNUE version lost badly to the best hybrid version, an unreleased follow-up to 03.00. It had learned from positions in actual games but not enough of the unusual positions that the engine sees while searching. Once those were added to the training data, it began to catch up. At around 100 million positions, it was finally ahead of that hybrid by about 43 Elo in internal match testing.

I also tried training on data from stronger engines. Surprisingly, a small model trained exclusively on external data played worse than one trained exclusively on Birbal's own data. A roughly equal mixture worked better in the experiments.

Increasing network width gave another modest improvement. A particularly long training run on the mini PC involved around 3.5 billion position presentations, counting repeated samples rather than distinct positions. The first attempt had to be restarted because of a data-handling bug. Despite some concerns about overfitting, the subsequent network gained around 40 Elo in testing.

The move to full NNUE for the main evaluation paid off. Now comes the rather less exciting part: confirming how strong it really is and trying to make the engine better still.

</details>

<details>
<summary>Version history</summary>

Versions use the format `MM.mm`, with the first two digits identifying major versions and the last two minor updates. Ratings, where available, are approximate internal estimates.

| Version | Est. Elo | Changes |
| --- | ---: | --- |
| 04.02 | 3540 | Search rewritten from the ground up and retuned over short and long games; same networks as 04.01 |
| 04.01 | 3460 | New endgame network in place of the remaining hand-crafted evaluation; improved and retuned search |
| 04.00 | 3400 | Full NNUE for positions with more than seven pieces; uncertainty outputs; improved transposition table usage |
| 03.00 | 3300 | Self-trained small neural evaluator alongside HCE; simpler, faster search; training code included |
| 02.08 | — | Improved use of stored positions and move history; protocol and en passant fixes; modest speed improvements |
| 02.07 | — | Expanded, self-play-trained evaluation with king-dependent piece placement and improved pawn and closed-position evaluation; faster execution |
| 02.06 | 3240 | Roughly 25% faster search; improved reply history, extensions for standout moves and tuning across time controls |
| 02.05 | 3200 | Dedicated neural evaluation for endgames with seven or fewer pieces, including improved bishop-and-knight mate play |
| 02.04 | 3190 | Early uncertainty-aware search; capture and check handling fixes; speed improvements |
| 02.03 | 3180 | Revised king safety, including checks and multiple attackers; roughly 25% faster search |
| 02.02 | — | Removed ineffective search rules; hash and move overhead settings; browser time management |
| 02.01 | 3160 | Reworked king safety, endgame evaluation and search; draw, clock and lone-minor endgame fixes; initially untuned |
| 02.00 | 3050 | Rebuilt and self-play-tuned evaluation; faster search; improved mate and draw handling |
| 01.01 | 2740 | Revised search; browser display of three candidate lines and depth; move undo |
| 01.00 | 2390 | First C++ engine with search and evaluation, playable in the browser |
| 00.00 | — | Playable chessboard with random legal moves |

</details>

## Acknowledgements

I started Birbal over a short break in high school, without much prior experience in chess engine development, just a love for programming. I wanted to see how strong an engine I could build. However, if it was just me and a computer, this would have taken me years. A lot of things helped me learn how to build something like this, so a big thanks to them:

- Chess Programming Wiki
- TalkChess forum
- Stockfish
- Ethereal
- Leela Chess Zero and its open training data
- Lichess open database
- Syzygy endgame tablebases (used to train the endgame network)
- Computer Chess Rating Lists (CCRL)
- fastchess

## License

Birbal is distributed under the [GNU General Public License v3.0](LICENSE).
