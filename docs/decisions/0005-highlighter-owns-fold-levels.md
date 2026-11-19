# 0005: The highlighter is the single authority on fold levels

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from the README
- **Modules:** `syntax/`, `editor/`

## Context

Folding needs to know where a region opens and closes. A brace inside a string or a comment is not a region, and only the lexer knows which braces those are.

## Decision

`Highlighter` computes a fold level for each block while it lexes and stores it in `BlockData::foldingIndent`. The fold controller and the gutter read that value and compute nothing themselves. Lexer state, the embedded-language index, and fold depth are bit-packed into the block state `QSyntaxHighlighter` carries from one block to the next.

## Rationale

- A second pass that found braces on its own would disagree with the highlighter about strings and comments.
- `QSyntaxHighlighter` re-runs the next block when a block's state changes. Putting fold depth in that state makes an edit cascade exactly as far as the depth changes and no further.
- `BlockData` is the only `QTextBlockUserData` subclass in the application. `QTextBlock::setUserData` deletes the previous object, so two subsystems attaching their own would free each other's.

## Alternatives rejected

None recorded.

## Consequences

- A new fold mode is added in `Highlighter::highlightBlock`, not in `FoldController`.
- Anything else that needs per-block data adds a field to `BlockData`. It does not create another user-data class.
- The packed state has 8 bits for the lexer state, 8 for the embedded language's index, and the rest for depth. Those widths bound how many multiline string rules one language can have and how many languages can be embedded.
- Heading mode (Markdown) reuses the depth bits as a mask of open heading levels.

## Sources

README, Architecture; comments in `syntax/BlockData.h` and `syntax/Highlighter.cpp`.
