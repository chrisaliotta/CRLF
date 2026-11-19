#pragma once

#include <QRegularExpression>
#include <QString>

// The types of the syntax engine: what a language definition is made of.

enum class TokenRole {
    Text,
    Keyword,
    Type,
    String,
    Number,
    Comment,
    Preprocessor,
    Function,
    Operator,
};

enum class FoldMode {
    None,
    Delimiter,
    Indent,
    // Markdown-style: a heading of level N owns everything up to the next
    // heading of level <= N.
    Heading,
};

struct FoldPair {
    QString open;
    QString close;
};

inline TokenRole tokenRoleFromName(const QString &name)
{
    if (name == QLatin1String("keyword")) return TokenRole::Keyword;
    if (name == QLatin1String("type")) return TokenRole::Type;
    if (name == QLatin1String("string")) return TokenRole::String;
    if (name == QLatin1String("number")) return TokenRole::Number;
    if (name == QLatin1String("comment")) return TokenRole::Comment;
    if (name == QLatin1String("preprocessor")) return TokenRole::Preprocessor;
    if (name == QLatin1String("function")) return TokenRole::Function;
    if (name == QLatin1String("operator")) return TokenRole::Operator;
    return TokenRole::Text;
}

inline FoldMode foldModeFromName(const QString &name)
{
    if (name == QLatin1String("delimiter")) return FoldMode::Delimiter;
    if (name == QLatin1String("indent")) return FoldMode::Indent;
    if (name == QLatin1String("heading")) return FoldMode::Heading;
    return FoldMode::None;
}

struct StringRule {
    QString start;
    QString end;
    QString escape;
    bool multiline = false;
};

struct PatternRule {
    TokenRole role = TokenRole::Text;
    QRegularExpression regex;
    // Also colors matches inside strings, e.g. variables substituted into
    // quoted text, which the string pass would otherwise paint over.
    bool insideStrings = false;
};

// A region whose lines are highlighted by another language, e.g. a Markdown
// fenced code block. `start` captures the language hint (fence info string)
// in group `languageCapture`; lines up to one matching `end` belong to it.
struct EmbedRule {
    QRegularExpression start;
    QRegularExpression end;
    int languageCapture = 1;
};

// A declaration pattern. `capture` is the group that holds the defined name.
struct SymbolRule {
    QRegularExpression regex;
    int capture = 1;
    // Kept on the open document only, so a local variable is not a project-wide name.
    bool local = false;
    // `capture` is a parameter list; each name in it is a declaration.
    bool params = false;
    // Prepended to the captured name, such as `@` for a Sass mixin, so the
    // name does not share a key with an identifier from another language.
    QString prefix;
};
