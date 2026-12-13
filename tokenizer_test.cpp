#include "parsing/parser.hpp"
#include "shared.hpp"

#include <iostream>
#include <string>

// =============================================
// Tokenizer test: reads queries from the UI, tokenizes them, and prints
// every token so the output can be checked by eye.
// =============================================

// Returns the name of a token type as printable text. Kept in this test
// file because the production header does not provide it.
static std::string getTokenTypeName(TokenType type) {
  switch (type) {
  case TokenType::KEYWORD_SELECT:
    return "KEYWORD_SELECT";
  case TokenType::KEYWORD_FROM:
    return "KEYWORD_FROM";
  case TokenType::KEYWORD_WHERE:
    return "KEYWORD_WHERE";
  case TokenType::KEYWORD_INSERT:
    return "KEYWORD_INSERT";
  case TokenType::KEYWORD_INTO:
    return "KEYWORD_INTO";
  case TokenType::KEYWORD_VALUES:
    return "KEYWORD_VALUES";
  case TokenType::KEYWORD_UPDATE:
    return "KEYWORD_UPDATE";
  case TokenType::KEYWORD_SET:
    return "KEYWORD_SET";
  case TokenType::KEYWORD_DELETE:
    return "KEYWORD_DELETE";
  case TokenType::KEYWORD_CREATE:
    return "KEYWORD_CREATE";
  case TokenType::KEYWORD_TABLE:
    return "KEYWORD_TABLE";
  case TokenType::KEYWORD_INT:
    return "KEYWORD_INT";
  case TokenType::KEYWORD_FLOAT:
    return "KEYWORD_FLOAT";
  case TokenType::KEYWORD_TEXT:
    return "KEYWORD_TEXT";
  case TokenType::IDENTIFIER:
    return "IDENTIFIER";
  case TokenType::INTEGER_LITERAL:
    return "INTEGER_LITERAL";
  case TokenType::FLOAT_LITERAL:
    return "FLOAT_LITERAL";
  case TokenType::STRING_LITERAL:
    return "STRING_LITERAL";
  case TokenType::OPERATOR_EQUAL:
    return "OPERATOR_EQUAL";
  case TokenType::OPERATOR_NOT_EQUAL:
    return "OPERATOR_NOT_EQUAL";
  case TokenType::OPERATOR_LESS:
    return "OPERATOR_LESS";
  case TokenType::OPERATOR_LESS_EQUAL:
    return "OPERATOR_LESS_EQUAL";
  case TokenType::OPERATOR_GREATER:
    return "OPERATOR_GREATER";
  case TokenType::OPERATOR_GREATER_EQUAL:
    return "OPERATOR_GREATER_EQUAL";
  case TokenType::COMMA:
    return "COMMA";
  case TokenType::LEFT_PAREN:
    return "LEFT_PAREN";
  case TokenType::RIGHT_PAREN:
    return "RIGHT_PAREN";
  case TokenType::STAR:
    return "STAR";
  case TokenType::SEMICOLON:
    return "SEMICOLON";
  case TokenType::END_OF_INPUT:
    return "END_OF_INPUT";
  }

  // Not reachable while every enum value has a case above. Present because
  // the compiler requires a return value on every path.
  return "UNKNOWN";
}

// Consumes every token in the list, printing one line per token.
// The loop ends after END_OF_INPUT, which is always the last token.
static void printAllTokens(TokenList &tokens) {
  int tokenNumber = 0;

  while (true) {
    Token currentToken = tokens.consumeCurrentToken();

    std::cout << "[" << tokenNumber << "] "
              << getTokenTypeName(currentToken.type) << "  '"
              << currentToken.text << "'" << std::endl;
    tokenNumber++;

    if (currentToken.type == TokenType::END_OF_INPUT) {
      break;
    }
  }
}

// Temporary stand-in so the test links before shared.cpp exists.
// The tokenizer test never displays tables, so this function is never called.
// The parameter is unnamed because the body does not use it, which also
// avoids an unused-parameter warning under -Wextra.
std::string cellToString(const TableCell &) { return ""; }

int main() {
  UIManager ui;

  std::cout << "Tokenizer test. Type a query, or 'exit' (or an empty line) "
               "to stop."
            << std::endl;

  while (true) {
    // Reads one line of SQL through the same function the real program uses.
    std::string query = ui.getQueryString();

    // An empty string is also treated as a stop signal so that a closed
    // input stream cannot cause an endless loop.
    if (query == "exit" || query.empty()) {
      break;
    }

    // A fresh list for every query, as Parser::parseQuery will do.
    TokenList tokens;
    tokenizeSql(query, tokens);

    printAllTokens(tokens);
    std::cout << std::endl;
  }

  return 0;
}
