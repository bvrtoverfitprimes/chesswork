# Birbal

Birbal is an open-source UCI chess engine written in C++. A serious amateur effort in computer chess combining custom search algorithms, NNUE-based evaluation, and experimental optimizations in pursuit understanding.

Birbal runs as a standalone engine in any UCI-compatible chess GUI. It also runs in the browser through WebAssembly.

[Download Birbal](https://github.com/bvrtoverfitprimes/chesswork/releases) · [Development history](#development) · [Build from source](#building)

## Playing strength

The latest version, 04.00, is estimated at around 3540 Elo from preliminary fast-game testing. Longer matches are still needed to establish how well that estimate holds up at other time controls.

![Estimated Elo progression of Birbal](assets/elo.svg)

The ratings throughout this README are development estimates, not independently established CCRL or CEGT ratings. The target for this version was 3500 Elo; reaching it in internal testing is a milestone, not the end of testing.

## Using Birbal

Download the latest binary from the [releases page](https://github.com/bvrtoverfitprimes/chesswork/releases) and load it as a UCI engine in your preferred chess GUI.

- `avx2`: for x86-64 processors supporting AVX2.
- `x86-64`: for older or otherwise incompatible x86-64 processors.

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

Evaluation in 04.00 is split into two parts:

- With more than seven pieces on the board, a large NNUE evaluates the position. It has a width of 768 for each side, king-dependent weights and bucketing by piece count.
- With seven or fewer pieces, a dedicated endgame network works alongside the hand-crafted evaluation and endgame rules developed earlier in the project.

The larger network has three outputs: a position score and two estimates of how much that score could be too high or too low. I call the latter two *doubt*. Rather than relying on the evaluation equally at every node, Birbal uses these estimates to be more conservative about pruning positions where the network is less certain. Whether the added complexity is worthwhile remains an ongoing area of testing.

The main network is trained on a mixture of self-generated data and open datasets containing positions evaluated by stronger engines. The self-generated data includes both positions reached in actual games and positions encountered during search. The distinction turned out to be quite important during training.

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

The expected node count for 04.00 is `826418`. On Windows, use `birbal.exe bench` instead. Perft tests and the benchmark check engine behavior; playing strength is assessed separately through engine matches.

The repository contains the following directories:

| Directory | Contents |
| --- | --- |
| [src/](src/) | Engine source |
| [networks/](networks/) | Neural network weights |
| [web/](web/) | Browser interface and WebAssembly build |
| [training/](training/) | Training code for the smaller 03.00 network |
| [tests/](tests/) | Move generation tests |
| [assets/](assets/) | README assets |

## Development

Most of Birbal's early development was spent on hand-crafted evaluation (HCE). I wanted to understand how classical engines became so strong before trying a neural network. Getting the endgames right was a particularly interesting problem, but after adding a dedicated endgame network, the bigger limitation turned out to be the middlegame. Tuning the evaluation through self-play and evolutionary methods helped, although the gains became increasingly small.

I initially avoided replacing the entire evaluation with NNUE. In 03.00, a small network trained on Birbal's own evaluations took over some of the finer details while the larger hand-crafted features remained. That made the engine both faster and stronger. I also began experimenting with uncertainty-aware evaluation and search; the early doubt experiments showed a gain of around 15 Elo, although that was close to the noise in the results.

By the time 03.00 was playing at roughly 3300 Elo, the small network was running out of capacity. Doubling its training data improved its measured accuracy by only around 2%. Increasing its width yielded a promising early gain of around 50 Elo, at the expense of speed, so I decided to try a substantially larger network instead.

<details>
<summary>Training 04.00</summary>

The plan was originally to train the network exclusively on Birbal's own games and evaluations. The problem was not building the network so much as generating enough data for it. What started as one PC eventually became a small collection of machines: a desktop, a laptop, a Chromebook (yes, really), and a headless mini PC. The mini PC ended up producing around half of the games.

Shorter search times during self-play allowed me to roughly double the rate of game generation without a noticeable loss in the resulting network's quality. Initializing a larger network from the smaller one rather than starting over also improved measured accuracy by about 2%.

The first full NNUE version lost badly to the best hybrid version, an unreleased follow-up to 03.00. It had learned from positions in actual games but not enough of the unusual positions that the engine sees while searching. Once those were added to the training data, it began to catch up. At around 100 million positions, it was finally ahead of that hybrid by about 43 Elo in internal match testing.

I also tried training on data from stronger engines. Surprisingly, a small model trained exclusively on external data played worse than one trained exclusively on Birbal's own data. A roughly equal mixture worked better in the experiments.

Increasing network width gave another modest improvement. A particularly long training run on the mini PC involved around 3.5 billion position presentations, counting repeated samples rather than distinct positions. The first attempt had to be restarted because of a data-handling bug. Despite some concerns about overfitting, the subsequent network gained around 40 Elo in testing.

The move to full NNUE for the main evaluation paid off. The first quick tests of 04.00 put Birbal above the 3500 Elo target. Now comes the rather less exciting part: confirming those numbers and trying to make the engine better still.

</details>

<details>
<summary>Version history</summary>

Versions use the format `MM.mm`, with the first two digits identifying major releases and the last two minor updates. Ratings, where available, are approximate internal estimates.

| Version | Est. Elo | Changes |
| --- | ---: | --- |
| 04.00 | 3540 | Full NNUE for positions with more than seven pieces; uncertainty outputs; improved transposition table usage |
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

I started Birbal over a short break in high school, without much prior experience in chess engine development. I just wanted to see how strong an engine I could build.

## License

Birbal is distributed under the [GNU General Public License v3.0](LICENSE).
