#include "parsing/parser.hpp"
#include "shared.hpp"

#include <stdexcept>
#include <string>

// =============================================
// Helpers (private to this file)
// =============================================

// Describes a token for use inside an error message. END_OF_INPUT has no
// text, so it is described in words instead of as an empty pair of quotes.
static std::string describeFoundToken(const Token &token) {
  if (token.type == TokenType::END_OF_INPUT) {
    return "the end of the query";
  }
  return "'" + token.text + "'";
}

// Consumes the current token when it has the expected type and returns it.
// A different type means the query does not follow the grammar, so an error
// naming both the expected and the found token is thrown.
static Token expectToken(TokenList &tokens, TokenType expectedType,
                         const std::string &expectedDescription) {
  const Token &currentToken = tokens.peekCurrentToken();

  if (currentToken.type != expectedType) {
    throw std::runtime_error("Expected " + expectedDescription + " but found " +
                             describeFoundToken(currentToken));
  }

  return tokens.consumeCurrentToken();
}

// Consumes one value token (integer, decimal, or string) and converts it to
// a TableCell. The token type decides which TableCell constructor runs, so
// the cell gets the matching DataType automatically.
static TableCell readValueAsCell(TokenList &tokens) {
  Token valueToken = tokens.consumeCurrentToken();

  if (valueToken.type == TokenType::INTEGER_LITERAL) {
    // std::stoi reads the digits of the text and returns an int. It throws
    // std::out_of_range when the number does not fit into an int.
    try {
      return TableCell(std::stoi(valueToken.text));
    } catch (const std::out_of_range &) {
      throw std::runtime_error("The number '" + valueToken.text +
                               "' is too large");
    }
  }

  if (valueToken.type == TokenType::FLOAT_LITERAL) {
    // std::stod does the same for numbers with a decimal point.
    try {
      return TableCell(std::stod(valueToken.text));
    } catch (const std::out_of_range &) {
      throw std::runtime_error("The number '" + valueToken.text +
                               "' is too large");
    }
  }

  if (valueToken.type == TokenType::STRING_LITERAL) {
    // The tokenizer already removed the quotes.
    return TableCell(valueToken.text);
  }

  throw std::runtime_error("Expected a value (number or 'text') but found " +
                           describeFoundToken(valueToken));
}

// Consumes one operator token and returns the CompareOp that the executor
// understands. Any other token is not an operator, so the query is malformed.
static CompareOp readCompareOp(TokenList &tokens) {
  Token operatorToken = tokens.consumeCurrentToken();

  switch (operatorToken.type) {
  case TokenType::OPERATOR_EQUAL:
    return CompareOp::EQ;
  case TokenType::OPERATOR_NOT_EQUAL:
    return CompareOp::NE;
  case TokenType::OPERATOR_LESS:
    return CompareOp::LT;
  case TokenType::OPERATOR_LESS_EQUAL:
    return CompareOp::LE;
  case TokenType::OPERATOR_GREATER:
    return CompareOp::GT;
  case TokenType::OPERATOR_GREATER_EQUAL:
    return CompareOp::GE;
  default:
    throw std::runtime_error(
        "Expected a comparison operator (=, !=, <>, <, <=, >, >=) but found " +
        describeFoundToken(operatorToken));
  }
}

// Consumes one column type keyword (INT, FLOAT, or TEXT) from a CREATE
// TABLE column list and returns the matching DataType.
static DataType readColumnDataType(TokenList &tokens) {
  Token typeToken = tokens.consumeCurrentToken();

  if (typeToken.type == TokenType::KEYWORD_INT) {
    return DataType::INT;
  }
  if (typeToken.type == TokenType::KEYWORD_FLOAT) {
    return DataType::FLOAT;
  }
  if (typeToken.type == TokenType::KEYWORD_TEXT) {
    return DataType::TEXT;
  }

  throw std::runtime_error("Expected a column type (INT, FLOAT, or TEXT) "
                           "but found " +
                           describeFoundToken(typeToken));
}

// =============================================
// One function per statement type (private to this file)
// =============================================

// Parses an optional "WHERE column operator value" clause. When the next
// token is not WHERE, the returned condition has present == false, which
// the executor treats as "match every row".
static Condition parseOptionalWhereClause(TokenList &tokens) {
  Condition condition;

  if (tokens.peekCurrentToken().type != TokenType::KEYWORD_WHERE) {
    return condition;
  }

  tokens.consumeCurrentToken(); // skip the WHERE keyword
  condition.present = true;
  condition.columnName =
      expectToken(tokens, TokenType::IDENTIFIER, "a column name").text;
  condition.op = readCompareOp(tokens);
  condition.value = readValueAsCell(tokens);

  return condition;
}

// Parses: SELECT * FROM table [WHERE ...]
//     or: SELECT column , column FROM table [WHERE ...]
static Query parseSelectStatement(TokenList &tokens) {
  Query query;
  query.type = QueryType::SELECT_QUERY;

  expectToken(tokens, TokenType::KEYWORD_SELECT, "SELECT");

  if (tokens.peekCurrentToken().type == TokenType::STAR) {
    // "*" means all columns, which shared.hpp represents as an empty list.
    tokens.consumeCurrentToken();
  } else {
    // One column name, then another for every comma that follows.
    while (true) {
      query.columns.push_back(
          expectToken(tokens, TokenType::IDENTIFIER, "a column name").text);

      if (tokens.peekCurrentToken().type != TokenType::COMMA) {
        break;
      }
      tokens.consumeCurrentToken(); // skip the comma
    }
  }

  expectToken(tokens, TokenType::KEYWORD_FROM, "FROM");
  query.tableName =
      expectToken(tokens, TokenType::IDENTIFIER, "a table name").text;
  query.condition = parseOptionalWhereClause(tokens);

  return query;
}

// Parses: DELETE FROM table [WHERE ...]
static Query parseDeleteStatement(TokenList &tokens) {
  Query query;
  query.type = QueryType::DELETE_QUERY;

  expectToken(tokens, TokenType::KEYWORD_DELETE, "DELETE");
  expectToken(tokens, TokenType::KEYWORD_FROM, "FROM");
  query.tableName =
      expectToken(tokens, TokenType::IDENTIFIER, "a table name").text;
  query.condition = parseOptionalWhereClause(tokens);

  return query;
}

// Parses: INSERT INTO table VALUES ( value , value , ... )
static Query parseInsertStatement(TokenList &tokens) {
  Query query;
  query.type = QueryType::INSERT_QUERY;

  expectToken(tokens, TokenType::KEYWORD_INSERT, "INSERT");
  expectToken(tokens, TokenType::KEYWORD_INTO, "INTO");
  query.tableName =
      expectToken(tokens, TokenType::IDENTIFIER, "a table name").text;
  expectToken(tokens, TokenType::KEYWORD_VALUES, "VALUES");
  expectToken(tokens, TokenType::LEFT_PAREN, "'('");

  // One value, then another for every comma that follows.
  while (true) {
    query.values.push_back(readValueAsCell(tokens));

    if (tokens.peekCurrentToken().type != TokenType::COMMA) {
      break;
    }
    tokens.consumeCurrentToken(); // skip the comma
  }

  expectToken(tokens, TokenType::RIGHT_PAREN, "')'");

  return query;
}

// Parses: UPDATE table SET column = value , column = value [WHERE ...]
static Query parseUpdateStatement(TokenList &tokens) {
  Query query;
  query.type = QueryType::UPDATE_QUERY;

  expectToken(tokens, TokenType::KEYWORD_UPDATE, "UPDATE");
  query.tableName =
      expectToken(tokens, TokenType::IDENTIFIER, "a table name").text;
  expectToken(tokens, TokenType::KEYWORD_SET, "SET");

  // One "column = value" pair, then another for every comma that follows.
  while (true) {
    Assignment assignment;
    assignment.columnName =
        expectToken(tokens, TokenType::IDENTIFIER, "a column name").text;
    expectToken(tokens, TokenType::OPERATOR_EQUAL, "'='");
    assignment.value = readValueAsCell(tokens);
    query.assignments.push_back(assignment);

    if (tokens.peekCurrentToken().type != TokenType::COMMA) {
      break;
    }
    tokens.consumeCurrentToken(); // skip the comma
  }

  query.condition = parseOptionalWhereClause(tokens);

  return query;
}

// Parses: CREATE TABLE table ( name TYPE , name TYPE , ... )
static Query parseCreateStatement(TokenList &tokens) {
  Query query;
  query.type = QueryType::CREATE_QUERY;

  expectToken(tokens, TokenType::KEYWORD_CREATE, "CREATE");
  expectToken(tokens, TokenType::KEYWORD_TABLE, "TABLE");
  query.tableName =
      expectToken(tokens, TokenType::IDENTIFIER, "a table name").text;
  expectToken(tokens, TokenType::LEFT_PAREN, "'('");

  // One "name TYPE" pair, then another for every comma that follows.
  while (true) {
    Column column;
    column.name =
        expectToken(tokens, TokenType::IDENTIFIER, "a column name").text;
    column.type = readColumnDataType(tokens);
    query.schema.push_back(column);

    if (tokens.peekCurrentToken().type != TokenType::COMMA) {
      break;
    }
    tokens.consumeCurrentToken(); // skip the comma
  }

  expectToken(tokens, TokenType::RIGHT_PAREN, "')'");

  return query;
}

// =============================================
// Public endpoint declared in shared.hpp
// =============================================

// Tokenizes the SQL, hands the tokens to the function for the statement
// type, and checks that nothing unexpected follows the statement.
// Throws std::runtime_error with a readable message on any syntax error.
Query Parser::parseQuery(const std::string &sql) const {
  TokenList tokens;
  tokenizeSql(sql, tokens);

  // The first token decides which kind of statement this is.
  TokenType firstTokenType = tokens.peekCurrentToken().type;
  Query query;

  if (firstTokenType == TokenType::KEYWORD_SELECT) {
    query = parseSelectStatement(tokens);
  } else if (firstTokenType == TokenType::KEYWORD_INSERT) {
    query = parseInsertStatement(tokens);
  } else if (firstTokenType == TokenType::KEYWORD_UPDATE) {
    query = parseUpdateStatement(tokens);
  } else if (firstTokenType == TokenType::KEYWORD_DELETE) {
    query = parseDeleteStatement(tokens);
  } else if (firstTokenType == TokenType::KEYWORD_CREATE) {
    query = parseCreateStatement(tokens);
  } else {
    throw std::runtime_error(
        "Expected SELECT, INSERT, UPDATE, DELETE, or CREATE but found " +
        describeFoundToken(tokens.peekCurrentToken()));
  }

  // A trailing semicolon is allowed but not required.
  if (tokens.peekCurrentToken().type == TokenType::SEMICOLON) {
    tokens.consumeCurrentToken();
  }

  // Anything left over, such as "SELECT * FROM t garbage", is an error.
  expectToken(tokens, TokenType::END_OF_INPUT, "the end of the query");

  return query;
}
