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

- Input Persistent rejects is not always rejected here, and `deriving Eq, Show` without parentheses, which it cannot
  use, is an error.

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
