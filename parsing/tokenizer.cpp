#include "parsing/parser.hpp"

#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <string>

// =============================================
// TokenList: singly linked list of tokens
// =============================================

// Starts as an empty list: no nodes and no current position.
TokenList::TokenList() {
  firstNode = nullptr;
  lastNode = nullptr;
  currentNode = nullptr;
}

// Frees every node. Each node was created with `new` in appendToken,
// so each one must be released with `delete` exactly once.
TokenList::~TokenList() {
  TokenNode *nodeToDelete = firstNode;

  while (nodeToDelete != nullptr) {
    // The next pointer is saved first because the node cannot be
    // read after it has been deleted.
    TokenNode *nextNode = nodeToDelete->next;
    delete nodeToDelete;
    nodeToDelete = nextNode;
  }
}

// Adds one token at the end of the list. Keeping lastNode makes this a
// constant-time operation, because the list never has to be walked.
void TokenList::appendToken(TokenType type, const std::string &text) {
  TokenNode *newNode = new TokenNode();
  newNode->token.type = type;
  newNode->token.text = text;

  if (firstNode == nullptr) {
    // First token: the node is the start, the end, and the current position.
    firstNode = newNode;
    lastNode = newNode;
    currentNode = newNode;
  } else {
    // Later tokens: link the old last node to the new one, then move the end.
    lastNode->next = newNode;
    lastNode = newNode;
  }
}

// Returns the token at the current position without moving.
const Token &TokenList::peekCurrentToken() const {
  if (currentNode == nullptr) {
    throw std::runtime_error("Cannot read a token from an empty token list");
  }
  return currentNode->token;
}

// Returns a copy of the current token and moves to the next node.
// The position stops at END_OF_INPUT so the parser can never run off the end.
Token TokenList::consumeCurrentToken() {
  if (currentNode == nullptr) {
    throw std::runtime_error("Cannot read a token from an empty token list");
  }

  Token tokenToReturn = currentNode->token;

  if (currentNode->token.type != TokenType::END_OF_INPUT) {
    currentNode = currentNode->next;
  }

  return tokenToReturn;
}

//================================================================================

// =============================================
// Helpers (private to this file)
// =============================================

// Returns a copy of the text with every lowercase letter made uppercase.
// Used to match keywords regardless of how they were typed.
static std::string convertToUpperCase(const std::string &text) {
  std::string upperCaseText = text;

  for (size_t index = 0; index < upperCaseText.size(); index++) {
    if (upperCaseText[index] >= 'a' && upperCaseText[index] <= 'z') {
      // In ASCII, uppercase letters sit a fixed distance below lowercase
      // ones. Subtracting 'a' and adding 'A' applies that shift.
      upperCaseText[index] = upperCaseText[index] - 'a' + 'A';
    }
  }

  return upperCaseText;
}

// Returns true when the whole word is a number: an optional '-', digits,
// and optionally a '.' followed by more digits. Sets `hasDecimalPoint`
// so the caller can tell integers from decimals.
static bool isNumberWord(const std::string &word, bool &hasDecimalPoint) {
  hasDecimalPoint = false;
  size_t index = 0;

  // Optional minus sign.
  if (index < word.size() && word[index] == '-') {
    index++;
  }

  // At least one digit is required before any decimal point.
  size_t digitsBeforePoint = 0;
  while (index < word.size() && word[index] >= '0' && word[index] <= '9') {
    index++;
    digitsBeforePoint++;
  }
  if (digitsBeforePoint == 0) {
    return false;
  }

  // Digits only: a whole number such as 42 or -7.
  if (index == word.size()) {
    return true;
  }

  // Anything other than a decimal point after the digits, such as "12abc",
  // means the word is not a number.
  if (word[index] != '.') {
    return false;
  }
  hasDecimalPoint = true;
  index++; // skip the decimal point

  // At least one digit is required after the decimal point.
  size_t digitsAfterPoint = 0;
  while (index < word.size() && word[index] >= '0' && word[index] <= '9') {
    index++;
    digitsAfterPoint++;
  }

  // Valid only if digits follow the point and nothing else is left over.
  return digitsAfterPoint > 0 && index == word.size();
}

// Returns a copy of the query in which a ';' at the very end is separated
// from the word before it by a space. Users usually type "... = 5;" with the
// semicolon attached, and word-by-word splitting would otherwise treat
// "5;" as a single word.
static std::string separateTrailingSemicolon(const std::string &sql) {
  std::string spacedSql = sql;

  // Walk backwards over trailing whitespace. After the loop,
  // lastCharacterEnd is the position just after the last visible character.
  size_t lastCharacterEnd = spacedSql.size();
  while (lastCharacterEnd > 0 && (spacedSql[lastCharacterEnd - 1] == ' ' ||
                                  spacedSql[lastCharacterEnd - 1] == '\t' ||
                                  spacedSql[lastCharacterEnd - 1] == '\n' ||
                                  spacedSql[lastCharacterEnd - 1] == '\r')) {
    lastCharacterEnd--;
  }

  // If the last visible character is ';', insert a space right before it.
  // An extra space is harmless because whitespace is skipped anyway.
  if (lastCharacterEnd > 0 && spacedSql[lastCharacterEnd - 1] == ';') {
    spacedSql.insert(lastCharacterEnd - 1, " ");
  }

  return spacedSql;
}

// =============================================
// Public endpoint declared in parser.hpp
// =============================================

// Reads the query word by word, gives each word a token type, and appends
// it to the list. The list always ends with END_OF_INPUT. The tokenizer
// only labels words; deciding whether the sequence is valid SQL is the
// parser's job.
void tokenizeSql(const std::string &sql, TokenList &tokens) {
  // The stream hands out one whitespace-separated word per read.
  // The stream hands out one whitespace-separated word per read.
  std::istringstream wordReader(separateTrailingSemicolon(sql));
  std::string word;

  while (wordReader >> word) {
    TokenType tokenType = TokenType::IDENTIFIER;
    std::string tokenText = word;
    std::string upperCaseWord = convertToUpperCase(word);
    bool hasDecimalPoint = false;

    // --- Keywords ---
    if (upperCaseWord == "SELECT") {
      tokenType = TokenType::KEYWORD_SELECT;
    } else if (upperCaseWord == "FROM") {
      tokenType = TokenType::KEYWORD_FROM;
    } else if (upperCaseWord == "WHERE") {
      tokenType = TokenType::KEYWORD_WHERE;
    } else if (upperCaseWord == "INSERT") {
      tokenType = TokenType::KEYWORD_INSERT;
    } else if (upperCaseWord == "INTO") {
      tokenType = TokenType::KEYWORD_INTO;
    } else if (upperCaseWord == "VALUES") {
      tokenType = TokenType::KEYWORD_VALUES;
    } else if (upperCaseWord == "UPDATE") {
      tokenType = TokenType::KEYWORD_UPDATE;
    } else if (upperCaseWord == "SET") {
      tokenType = TokenType::KEYWORD_SET;
    } else if (upperCaseWord == "DELETE") {
      tokenType = TokenType::KEYWORD_DELETE;
    } else if (upperCaseWord == "CREATE") {
      tokenType = TokenType::KEYWORD_CREATE;
    } else if (upperCaseWord == "TABLE") {
      tokenType = TokenType::KEYWORD_TABLE;
    } else if (upperCaseWord == "INT") {
      tokenType = TokenType::KEYWORD_INT;
    } else if (upperCaseWord == "FLOAT") {
      tokenType = TokenType::KEYWORD_FLOAT;
    } else if (upperCaseWord == "TEXT") {
      tokenType = TokenType::KEYWORD_TEXT;

      // --- Comparison operators ---
    } else if (word == "=") {
      tokenType = TokenType::OPERATOR_EQUAL;
    } else if (word == "!=" || word == "<>") {
      // "<>" is the standard SQL spelling of "not equal".
      tokenType = TokenType::OPERATOR_NOT_EQUAL;
    } else if (word == "<") {
      tokenType = TokenType::OPERATOR_LESS;
    } else if (word == "<=") {
      tokenType = TokenType::OPERATOR_LESS_EQUAL;
    } else if (word == ">") {
      tokenType = TokenType::OPERATOR_GREATER;
    } else if (word == ">=") {
      tokenType = TokenType::OPERATOR_GREATER_EQUAL;

      // --- Punctuation ---
    } else if (word == ",") {
      tokenType = TokenType::COMMA;
    } else if (word == "(") {
      tokenType = TokenType::LEFT_PAREN;
    } else if (word == ")") {
      tokenType = TokenType::RIGHT_PAREN;
    } else if (word == "*") {
      tokenType = TokenType::STAR;
    } else if (word == ";") {
      tokenType = TokenType::SEMICOLON;

      // --- Quoted strings: 'Ali' becomes the text Ali ---
    } else if (word.size() >= 2 && word[0] == '\'' &&
               word[word.size() - 1] == '\'') {
      tokenType = TokenType::STRING_LITERAL;
      // Drop the first and last character, which are the quotes.
      tokenText = word.substr(1, word.size() - 2);

      // --- Numbers ---
    } else if (isNumberWord(word, hasDecimalPoint)) {
      if (hasDecimalPoint) {
        tokenType = TokenType::FLOAT_LITERAL;
      } else {
        tokenType = TokenType::INTEGER_LITERAL;
      }

      // --- Anything else is a table or column name ---
    } else {
      tokenType = TokenType::IDENTIFIER;
    }

    tokens.appendToken(tokenType, tokenText);
  }

  // The parser relies on this final token to know where the input stops.
  tokens.appendToken(TokenType::END_OF_INPUT, "");
}
