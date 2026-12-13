#ifndef PARSER_HPP
#define PARSER_HPP

#include <string>

// =============================================
// Internal header: connects tokenizer.cpp to parser.cpp.
// =============================================

// Every kind of word the tokenizer can recognize in a query.
enum class TokenType {
  // Keywords (matched case-insensitively)
  KEYWORD_SELECT,
  KEYWORD_FROM,
  KEYWORD_WHERE,
  KEYWORD_INSERT,
  KEYWORD_INTO,
  KEYWORD_VALUES,
  KEYWORD_UPDATE,
  KEYWORD_SET,
  KEYWORD_DELETE,
  KEYWORD_CREATE,
  KEYWORD_TABLE,

  // Column type names used in CREATE TABLE
  KEYWORD_INT,
  KEYWORD_FLOAT,
  KEYWORD_TEXT,

  // Names and values
  IDENTIFIER,      // table or column name
  INTEGER_LITERAL, // e.g. 42
  FLOAT_LITERAL,   // e.g. 3.14
  STRING_LITERAL,  // e.g. 'Ali'; stored without the quotes

  // Comparison operators
  OPERATOR_EQUAL,         // =
  OPERATOR_NOT_EQUAL,     // !=
  OPERATOR_LESS,          // <
  OPERATOR_LESS_EQUAL,    // <=
  OPERATOR_GREATER,       // >
  OPERATOR_GREATER_EQUAL, // >=

  // Punctuation
  COMMA,       // ,
  LEFT_PAREN,  // (
  RIGHT_PAREN, // )
  STAR,        // *
  SEMICOLON,   // ;

  // Always the last token, so the parser never runs past the end.
  END_OF_INPUT
};

// One word of the query together with the type the tokenizer gave it.
struct Token {
  TokenType type = TokenType::END_OF_INPUT;
  std::string text;
};

// One node of the linked list: a token and a pointer to the next node.
struct TokenNode {
  Token token;
  TokenNode *next = nullptr; // nullptr marks the last node
};

// A singly linked list of tokens. The tokenizer appends to the end and
// the parser reads from the front. The list frees its nodes when destroyed.
class TokenList {
public:
  TokenList();
  ~TokenList();

  // Copying would make two lists free the same nodes, so it is forbidden.
  TokenList(const TokenList &) = delete;
  TokenList &operator=(const TokenList &) = delete;

  // Used by the tokenizer: adds one token at the end of the list.
  void appendToken(TokenType type, const std::string &text);

  // Used by the parser: returns the current token without moving past it.
  const Token &peekCurrentToken() const;

  // Used by the parser: returns the current token, then moves to the next.
  // Stops at END_OF_INPUT, so repeated calls there keep returning it.
  Token consumeCurrentToken();

private:
  TokenNode *firstNode;   // start of the list
  TokenNode *lastNode;    // end of the list, makes appending fast
  TokenNode *currentNode; // the parser's current position
};

// Splits the query into words, gives each word a token type, and appends
// the tokens to `tokens`, finishing with END_OF_INPUT.
void tokenizeSql(const std::string &sql, TokenList &tokens);

#endif
