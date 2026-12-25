/**
 * @file Haskell Persistent entity definition grammar for tree-sitter
 * @author Borys Lykah
 * @author Amaan Qureshi <amaanq12@gmail.com>
 * @license MIT
 */

/// <reference types="tree-sitter-cli/dsl" />
// @ts-check

// The lexical rules follow Database.Persist.Quasi.Internal of yesodweb/persistent.
const constructorId = /[\p{Lu}\p{Lt}][\p{L}\p{N}_']*/u;
const variableId = /[\p{Ll}_][\p{L}\p{N}_']*/u;

const decimal = /-?[0-9][0-9_]*/;

// The characters of a plain attribute; `=` separates a key from its value and `\\(`, `\\)` are literal parentheses.
const attributeName = /([\p{L}\p{N}_@.\-\[\]':,~]|\\[()])([\p{L}\p{N}_@.\-\[\]'"!:,~]|\\[()])*/u;

/**
 * Creates a rule to match one or more of the rules separated by a comma
 *
 * @param {Rule} rule
 * @param {Rule} separator
 *
 * @return {SeqRule}
 */
function sep1(rule, separator) {
  return seq(rule, repeat(seq(separator, rule)));
}

module.exports = grammar({
  name: "haskell_persistent",

  extras: ($) => [/\p{Zs}/u, /\t/, /\n/, /\r/, $.comment],

  externals: ($) => [
    $._newline,
    $._indent,
    $._dedent,
    $._layout_start,
    $._integer_value,
    $._float_value,
    $._text_value,
    $.attribute_parenthetical,
    $._named_key,
    $._error_sentinel,
  ],

  inline: ($) => [$._type_atom, $._field_name, $._qualified_tycon],

  // Only the indented line after it tells an extra block header from a unique constraint.
  conflicts: ($) => [[$.extra_block, $._list_of_fields]],

  word: ($) => $.variable,

  rules: {
    persistent_definitions: ($) => seq(optional($._layout_start), repeat($.entity_definition)),

    entity_definition: ($) => seq($._entity_header, optional(seq($._indent, $.entity_body, $._dedent))),

    entity_body: ($) => repeat1($._entity_line_definition),

    is_sum_marker: (_) => "+",

    // declared before `attribute_name` so that they win a tie with it
    constructor: (_) => constructorId,

    variable: (_) => variableId,

    comment: (_) => /(#|--).*/,

    _entity_header: ($) =>
      seq(optional($.is_sum_marker), field("name", $.type_name), alias(repeat($._attribute), $.attributes), $._newline),

    _entity_line_definition: ($) =>
      choice(
        seq(
          choice(
            $.surrogate_key,
            $.natural_key,
            $.field_definition,
            $.unique_constraint,
            $.foreign_constraint,
            $.entity_deriving,
          ),
          $._newline,
        ),
        $.extra_block,
      ),

    // A capitalized line followed by deeper indented lines, kept by Persistent as free-form text.
    extra_block: ($) =>
      prec.dynamic(
        1,
        seq(
          field("name", $.constructor),
          optional(alias($._extra_attributes, $.attributes)),
          $._indent,
          repeat1(seq($.extra_line, $._newline)),
          $._dedent,
        ),
      ),

    // Until the indented line, the words after the name also read as the fields of a unique constraint.
    _extra_attributes: ($) =>
      repeat1(
        choice(
          alias($.variable, $.attribute_name),
          alias($._variable_key_value, $.attribute_key_value),
          // after a field name the scanner reads `sql=` as the key of a unique constraint
          alias($._named_key_value, $.attribute_key_value),
          $._attribute,
        ),
      ),

    _variable_key_value: ($) => seq(alias($.variable, $.attribute_name), $._assigned_value),

    extra_line: ($) => repeat1($._attribute),

    // after `Id` a parenthesis opens the type; without a type the attributes cannot start with one
    surrogate_key: ($) =>
      seq(
        "Id",
        optional(
          choice(
            seq(
              field("type", choice($.type_name, $.type_list, $.type_parens)),
              optional(alias(repeat1($._attribute), $.attributes)),
            ),
            alias($._untyped_id_attributes, $.attributes),
          ),
        ),
      ),

    _untyped_id_attributes: ($) =>
      seq(
        choice($.attribute_key_value, $.attribute_exclamation_mark, $.attribute_name, $.string),
        repeat($._attribute),
      ),

    natural_key: ($) => seq("Primary", $._list_of_fields, optional(alias($._trailing_attributes, $.attributes))),

    _field_name: ($) => $.variable,

    _list_of_fields: ($) => alias(repeat1($._field_name), $.fields),

    field_definition: ($) =>
      seq(
        optional($._field_strictness_prefix),
        field("name", $._field_name),
        field("type", $._type_atom),
        alias(repeat($._attribute), $.attributes),
      ),

    _field_strictness_prefix: (_) => /[~!]/,

    unique_constraint: ($) =>
      seq($.constructor, $._list_of_fields, optional(alias($._trailing_attributes, $.attributes))),

    foreign_constraint: ($) =>
      seq(
        "Foreign",
        $.type_name,
        repeat($.cascade_action),
        $.sql_constraint_name,
        $._list_of_fields,
        optional(seq("References", alias($._referenced_fields, $.references))),
        optional(alias($._trailing_attributes, $.attributes)),
      ),

    // the referenced columns may include `Id`
    _referenced_fields: ($) => alias(repeat1(choice($.variable, alias($.constructor, $.variable))), $.fields),

    cascade_action: (_) => token(prec(1, /On(Delete|Update)(Cascade|Restrict|SetNull|SetDefault|NoAction)/)),

    sql_constraint_name: (_) => /[a-zA-Z_]\w*/,

    // Persistent derives a list of class names; the parenthesized Haskell form is accepted too.
    entity_deriving: ($) =>
      seq(
        "deriving",
        optional(
          choice(
            repeat1(field("class", $._qualified_tycon)),
            seq("(", optional(sep1(field("class", $._qualified_tycon), $.comma)), ")"),
          ),
        ),
      ),

    comma: (_) => ",",

    // After a list of fields only an explicit `!` attribute or a `sql=`/`constraint=` pair can start the attributes.
    _trailing_attributes: ($) =>
      seq(choice($.attribute_exclamation_mark, alias($._named_key_value, $.attribute_key_value)), repeat($._attribute)),

    // `sql` or `constraint` directly before `=`; alone they are field names
    _named_key_value: ($) => seq(alias($._named_key, $.attribute_name), $._assigned_value),

    _attribute: ($) =>
      choice(
        $.attribute_key_value,
        $.attribute_exclamation_mark,
        $.attribute_name,
        $.attribute_parenthetical,
        $.string,
      ),

    attribute_exclamation_mark: (_) => token(seq("!", token.immediate(attributeName))),

    attribute_name: (_) => attributeName,

    attribute_key_value: ($) => seq($.attribute_name, $._assigned_value),

    _assigned_value: ($) =>
      seq(
        token.immediate("="),
        optional(
          choice(alias($._integer_value, $.integer), alias($._float_value, $.float), alias($._text_value, $.string)),
        ),
      ),

    // a quoted attribute, deprecated by Persistent
    string: (_) => token(seq('"', repeat(choice(/[^\\"\n]/, /\\./)), '"')),

    _type_atom: ($) => choice($.type_name, $.type_parens, $.type_list, $.type_tuple, $.type_literal),

    _type: ($) => choice($._type_atom, $.type_apply),

    type_apply: ($) => seq($._type_atom, repeat1(choice($._type_atom, alias($._variable_type, $.type_name)))),

    type_name: ($) => choice($._qualified_tycon, $.promoted),

    _variable_type: ($) => alias($.variable, $.type_variable),

    promoted: ($) => seq("'", $._qualified_tycon),

    _qualified_tycon: ($) => choice(alias($.constructor, $.type), $.qualified_type),

    qualified_type: ($) =>
      seq(
        // the precedence keeps `M.T` from lexing as `M` and an attribute `.T`
        repeat1(seq(alias($.constructor, $.module), token.immediate(prec(1, ".")))),
        alias(token.immediate(constructorId), $.type),
      ),

    type_parens: ($) => seq("(", choice($._type, alias($._variable_type, $.type_name)), ")"),

    type_list: ($) => seq("[", choice($._type, alias($._variable_type, $.type_name)), "]"),

    type_tuple: ($) => seq("(", $._type, repeat1(seq($.comma, $._type)), ")"),

    type_literal: ($) => choice($.string, alias(token(decimal), $.integer)),
  },
});
