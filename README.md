# Birbal

A serious amateur attempt at a chess engine, written in C++. Birbal started out playing random legal moves and now it searches millions of positions and judges them with a neural network trained for it. You can play it in the browser or use it in any chess program that supports UCI engines.

**Version:** 04.00 · **Language:** C++ · **Estimated Elo:** ~3540

## Play

- **In the browser:** download the project and open `web/play.html`
- **In a chess program:** download Birbal from the [releases page](https://github.com/bvrtoverfitprimes/chesswork/releases) and add it as a UCI engine. Take the `avx2` file unless your processor is older than about 2013, then take `x86-64`

Birbal is a single file. The networks are built in, so there is nothing else to set up.

## Strength

![Birbal's estimated Elo by version, from about 2390 in 01.00 to about 3540 in 04.00](assets/elo.svg)

## How it works

<details>
<summary><b>Architecture</b></summary>

- **Board:** legal moves only, checked against known move counts
- **Search:** alpha-beta with pruning, move ordering and a memory of seen positions
- **Evaluation:** one large neural network judges every position with more than seven pieces left
- **Neural network:** 768 wide for each side, with different weights depending on where the king stands and how many pieces are left. It gives three numbers instead of one: the score, how far too high that score might be, and how far too low. The last two are called doubt, and the more doubt there is, the more careful the search is before it skips anything
- **Endgames:** a separate small network and written endgame rules take over when seven or fewer pieces are left
- **Training:** the large network learned from Birbal's own games and from open databases of positions scored by stronger engines; the `training` folder still has the code for the small network of 03.00
- **Browser play:** the same C++ engine compiled to WebAssembly

</details>

## Building

You need a compiler with `#embed` support, such as GCC 15 or newer.

```
git clone https://github.com/bvrtoverfitprimes/chesswork
cd chesswork
make
```

| Command | What it does |
| --- | --- |
| `make` | builds Birbal for your own processor |
| `make ARCH=avx2` | builds it for any processor with AVX2 |
| `make ARCH=x86-64` | builds it for any 64-bit PC |
| `make test` | checks the move generator against known move counts |
| `make web` | builds the browser version, needs Emscripten |

On Windows with MinGW the command is `mingw32-make`. To check a build, run `birbal bench`. For 04.00 it should count 826418 nodes.

## Settings

| Option | Default | Range | Meaning |
| --- | --- | --- | --- |
| Hash | 32 | 1 to 16384 | memory for seen positions, in MB |
| Threads | 1 | 1 | Birbal uses one processor core |
| Move Overhead | 30 | 0 to 5000 | time kept in reserve for each move, in milliseconds |

Besides the UCI commands, Birbal also knows `eval`, `perft <depth>` and `bench`.

## Files

| Folder | What is in it |
| --- | --- |
| `src` | the engine |
| `networks` | the trained networks |
| `web` | the page to play in the browser |
| `training` | the code that trained the small network of 03.00 |
| `tests` | the move generator test |

## Versioning

Versions are written `MM.mm`: the first two digits are major updates, the last two are minor fixes.

<details>
<summary><b>Version history</b></summary>

- **04.00** (~3540 elo)**:** skipped a few steps and took a gamble; one large neural network replaces the written evaluation whenever more than seven pieces are left; it learned from Birbal's own games and from open databases of positions scored by stronger engines, and tells the search when it is unsure; better use of memory
- **03.00** (~3300 elo)**:** a small neural network, trained only on Birbal's own judgement of positions, now works alongside the written evaluation and replaces many of its finer rules; simpler search; training code included; much faster
- **02.08:** trusts what it remembers about a position more and learns from more of its moves; slightly faster; fixes garbled replies, ignored commands and impossible en passant squares
- **02.07:** a much larger evaluation, trained on Birbal's own games, that places pieces by where both kings stand and knows more about pawns and closed positions; runs faster than before
- **02.06** (~3240 elo)**:** searches about a quarter faster; remembers replies that worked, looks deeper when one move clearly stands out, and has its search retuned for short and long thinking together
- **02.05** (~3200 elo)**:** a small neural network, trained on endgames, takes over when seven or fewer pieces are left; wins and holds far more of them, such as bishop and knight against a lone king
- **02.04** (~3190 elo)**:** learns where its own judgement is unreliable and searches those positions with more care; fixes mistakes in how it handled captures and checks; slightly faster
- **02.03** (~3180 elo)**:** judges attacks on the king better, especially checks and several attackers at once; searches about a quarter faster
- **02.02:** simplified engine by removing two rules that did not help; adds memory and time reserve settings; Birbal now paces its own thinking on the play page
- **02.01** (~3160 elo)**:** king safety, endgame judgement and parts of the search redesigned; fixes for draws, clocks and lone-minor endings; not tuned yet
- **02.00** (~3050 elo)**:** evaluation rebuilt and tuned on Birbal's own games; sharper, faster search; misses fewer mates and draws
- **01.01** (~2740 elo)**:** play page shows Birbal's top three lines and search depth, and can undo moves; search rules reworked
- **01.00** (~2390 elo)**:** first real engine in C++, with its own search and evaluation, playable in the browser
- **00.00:** playable board, with Birbal choosing random legal moves

</details>

## Author Thinking (for whatever it matters and whoever that cares)

<details>
<summary><b>lots of yap</b></summary>

- Latest update: The gamble paid off. Birbal is full NNUE now and a quick test puts it a bit over 3500, which was the whole goal. Those were fast games though, so I'm waiting on the long ones before I fully believe it.


- I started this project out of pure leisure during a short break from everything going on. I'm (at the moment) by no means knowledgeable about how to make a chess engine, but I am an enthusiast at coding, so I'll try to get this engine as far as I can with my highschool skillset. Though nobody will probably read this, for what it's worth I'll try to document everything in here as best as possible and write my thinking as it comes along.
- I think to start, the best is to make this engine HCE (hand-crafted evaluation). From what I found online, HCE got really far before neural networks took over. However, I don't think I should stay on HCE for too long, because eventually we will outgrow it.
- HCE works well, however it looks like endgames are a particular struggle. I don't want to use a tablebase, but maybe a network trained on that works? UPDATE: The endgame network works well for now, maybe I will train it more or make it better somehow later on.
- We are hard plateauing. Turns out making an HCE engine better by hand is super challenging (as expected to be honest). But maybe an evolutionary approach holds up better? UPDATE: Evolution does do better, but not by much. Finetuning is really what it is okay at, for larger gains something else is needed.
- Located the problem, it's not endgames (thankfully) but middlegames (unfortunately). And it seems like speed is a serious problem too. Dissecting how the best classic engines got so good is proving hard, they really are a work of art.
- Okay, looks like maybe it is time to go towards an NNUE version of this engine. However, I'm not fully convinced we need it to take over the whole engine. Maybe keep the biggest features as the key players in the eval, then a very small network replaces the fine tuning that all the other features do. Maybe that is also faster. UPDATE: It worked. It's faster and stronger too, big W.
- An unusual idea came to me, what if the network also knows when it is unsure? If it thinks its own score might be wrong, the search should be more careful there. We can call it doubt for now. UPDATE: It helps, but only a little (around 15 elo, and even that is barely outside the noise).
- Plateauing again. Trying to aim around 3500 and a quick test put 03.00 somewhere around 3300. The tiny network is getting full, because doubling the training data only made it about 2% more accurate. Making it wider does help (around +50 Elo so far, though I stopped that match early), but it is also slower. Feels like we are squeezing the last drops out of this design.
- Okay, let's take the gamble and go full NNUE. No more hand-crafted evaluation, one big network that learns only from Birbal's own games and Birbal's own scores. It would probably be quicker to learn from a stronger engine's scores, but then it wouldn't really be Birbal anymore. If it takes longer, so be it. The old version stays packed away in case this flops.
- WOW NNUE IS HARD. Turns out the network's size isn't the hard part, the data is. Engines that did this with only their own games needed billions of positions. Also learned that free Google Colab bans chess training by name, so there goes that plan lol.
- So we need more computers. At the moment I was only using my PC so I got my laptop on this, then a Chromebook (yes, really), and then I found a mini PC lying around from a separate project. Getting them all connected was its own little adventure, and the mini PC runs with no screen because I ran out of monitors. UPDATE: The mini PC is a beast, it makes about half of all our games by itself.
- Some good news from testing: Birbal can think half as long per move and the network learns just as well, so we get about double the games for free. And growing a big network out of our small one, instead of starting from zero, made it about 2% better.
- So, right now the three helper computers are being set up to play Birbal against itself day and night, while this PC works on the new network and the engine around it. First real check is at 100 million positions. Let's see if the gamble pays off.
- Well, the first full network lost pretty badly to the old version. Turns out it was only learning from positions in real games, but the search spends most of its time in weird positions that never actually get played. Adding those in helped a lot, and by the middle of the night it had caught up.
- At around 100 million positions it finally beat the old version on a real clock (around +43 Elo). So the old one can stay packed away. Funny thing is, a small test network trained on only external data was way worse than one trained on only our own. About half and half works best though it seems.
- Made the network wider too. It's slower, but it plays better by just enough to be worth it.
- Did one really long training on the mini PC, about 3.5 billion positions if you count the repeats. The first try had a bug where it was mostly training on leftovers, so that had to be restarted. I was also worried about it just memorizing everything. It did a little, but it still came out around 40 Elo stronger.

</details>

## License

[GPL-3.0](LICENSE)
