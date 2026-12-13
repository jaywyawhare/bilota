---
hide:
  - toc
---

<div class="bl-hero" markdown>
<div markdown>
<p class="bl-eyebrow">UCI chess engine in C++20</p>

# Bilota

<p class="bl-lede">Principal variation search over bitboards, scored by an NNUE trained only on its own games. No dependencies, about 3085 Elo against limited Stockfish.</p>

[Get started](https://github.com/jaywyawhare/bilota#get-it){ .md-button .md-button--primary }
[How it works](architecture.md){ .md-button }
</div>
<img src="brand/bilota-mark.png" alt="">
</div>

<div class="bl-stats">
  <div class="bl-stat"><b>~3085</b><span>Elo vs limited Stockfish</span></div>
  <div class="bl-stat"><b>+115</b><span>Elo for the NNUE over the hand-written eval</span></div>
  <div class="bl-stat"><b>768 &times; 256</b><span>inputs by hidden units per side</span></div>
  <div class="bl-stat"><b>0</b><span>dependencies beyond the C++ standard library</span></div>
</div>

## Play it

`./bilota play` serves a board on `localhost:8080`. Pick a color, an engine rating from 1320 to 2900 or full strength, and a time per move. The page shows the engine's depth, eval and nodes after each move.

## Read

<div class="bl-cards">
  <a class="bl-card" href="architecture/"><strong>Architecture</strong><span>The source files, the board, the search and the evaluation.</span></a>
  <a class="bl-card" href="nnue/"><strong>NNUE</strong><span>The network, self-play data, training and the Elo of each round.</span></a>
  <a class="bl-card" href="testing/"><strong>Testing</strong><span>Correctness checks, sanitizers, bench, SPRT matches and rating against Stockfish.</span></a>
  <a class="bl-card" href="tuning/"><strong>Tuning</strong><span>Fitting the eval with the Texel tuner and the search constants with SPSA.</span></a>
  <a class="bl-card" href="https://github.com/jaywyawhare/bilota/blob/main/CONTRIBUTING.md"><strong>Contributing</strong><span>The issue and pull request flow, and what a change must prove.</span></a>
  <a class="bl-card" href="https://github.com/jaywyawhare/bilota/blob/main/roadmap.md"><strong>Roadmap</strong><span>What is built and what is planned: an opening book, Chess960 and pondering.</span></a>
</div>
