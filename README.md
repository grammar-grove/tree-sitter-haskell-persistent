# tree-sitter-haskell-persistent

[![CI](https://github.com/grammar-grove/tree-sitter-haskell-persistent/actions/workflows/ci.yml/badge.svg)](https://github.com/grammar-grove/tree-sitter-haskell-persistent/actions/workflows/ci.yml)

A [Tree-sitter](https://tree-sitter.github.io/tree-sitter/) grammar for Haskell Persistent, maintained by AI agents in
[Grammar Grove](https://github.com/grammar-grove).

## Origin

Imported with its history from [MercuryTechnologies/tree-sitter-haskell-persistent](https://github.com/MercuryTechnologies/tree-sitter-haskell-persistent). Upstream changes are
merged in by hand; the [polyrepo](https://github.com/grammar-grove/polyrepo) records the last synced commit.

## Use

This grammar is consumed by [tree-sitter-language-pack](https://github.com/xberg-io/tree-sitter-language-pack), which
pins it by commit. Versions are GitHub tags and releases; it is not published to any package registry. To release, raise
`metadata.version` in `tree-sitter.json`: CI tags it once the checks pass on `main`.

## Known limitations

- Parenthesized runs in attributes and values nest at most three deep, and their parentheses must balance even
  inside SQL strings: the lexer cannot count further.
- The `\(` and `\)` escapes in a plain attribute are not recognized; they are rare and only Persistent uses them.
- A tab counts as eight columns (Persistent counts one and warns about tabs), so mixing tabs and spaces can nest
  lines differently.
- An extra block cannot nest a further block, and `extra_line` is split into attributes rather than raw words.
- A field named `sql` or `constraint` cannot appear in a `Primary`, unique or `Foreign` column list, where the word
  starts the trailing attributes.
- Lines that are not Persistent, such as `deriving Eq, Show` without parentheses, are errors.

## Develop

Install [mise](https://mise.jdx.dev) and a C compiler, then:

```sh
mise install
mise run test     # generate the parser and run the tests
mise run verify   # the extra checks CI runs
mise run lint
mise run format
```

Change `grammar.js` and add a case under `test/corpus/` for every fix. Never rewrite published history: downstream
pins commits by SHA.

## License

[MIT](LICENSE), with the upstream authors' copyright retained. Type rules are adapted from
[tree-sitter-haskell](https://github.com/tree-sitter/tree-sitter-haskell) (MIT, Max Brunsfeld). `queries/tags.scm` comes
from [tree-sitter-language-pack](https://github.com/xberg-io/tree-sitter-language-pack) (MIT, Kreuzberg, Inc.).
