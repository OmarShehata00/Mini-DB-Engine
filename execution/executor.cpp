#include <stdexcept>

#include "Shared.hpp"

// convert from int to double
TableCell relativeToColumn(const TableCell& value, const Column& column)
{
    if (value.type == column.type)
        return value;

    if (value.type == DataType::INT && column.type == DataType::FLOAT)
        return TableCell(static_cast<double>(value.intValue));

    throw std::runtime_error("Type mismatch for column: " + column.name);
}

size_t findColumnIndex(const Table& table, const std::string& name)
{
    for (size_t i = 0; i < table.columns.size(); i++)
    {
        if (table.columns[i].name == name)
            return i;
    }
    throw std::runtime_error("Column doesn't exist: " + name);
}

bool Executor::rowMatches(const Table& table, const TableRow& row,
    const Condition& condition) {
    if (!condition.present)
        return true;

    Utils util;
    int columnIndex = -1;
    bool isFound = false;
    for (int i = 0; i < table.columns.size(); i++) {
        if (table.columns[i].name == condition.columnName) {
            columnIndex = i;
            break;
        }
    }
    if (columnIndex == -1) {
        throw std::runtime_error("Column didn't exist\n");
    }
    const TableCell& cell = row.cells[columnIndex];

    // INT and FLOAT are both numeric and compareCells handles them together,
    // so only a TEXT-versus-numeric pairing counts as a type mismatch.
    const bool cellIsText = cell.type == DataType::TEXT;
    const bool valueIsText = condition.value.type == DataType::TEXT;
    if (cellIsText != valueIsText) {
        throw std::runtime_error("Type Mismatch\n");
    }

    int comResult = util.compareCells(row.cells[columnIndex], condition.value);
    switch (condition.op) {
    case CompareOp::EQ:
        return comResult == 0;
    case CompareOp::NE:
        return comResult != 0;
    case CompareOp::GT:
        return comResult > 0;
    case CompareOp::GE:
        return comResult >= 0;
    case CompareOp::LE:
        return comResult <= 0;
    case CompareOp::LT:
        return comResult < 0;
    }
    throw std::runtime_error("Un_Defined Operator");
}

void addRow(Table& table, const std::vector<TableCell>& cells) {
    // Cell order must match Table::columns, so the counts must be equal.
    if (cells.size() != table.columns.size()) {
        throw std::invalid_argument(
            "addRow: cell count does not match column count");
    }

    // Wrap the cells in a TableRow and append it to the table.
    TableRow row;
    row.cells = cells;
    table.rows.push_back(row);
}

Table Executor::select(const Table& table, const Condition& condition,
    const std::vector<std::string>& columns) {
    Table result;
    result.name = table.name;

    // Step 1: decide which table columns to keep (by index).
    std::vector<size_t> keepIndexes;

    if (columns.empty()) {
        // Empty list means "*": keep every column.
        for (size_t i = 0; i < table.columns.size(); i++)
            keepIndexes.push_back(i);
    }

    else {
        // Keep the columns in the order the query asked for them.
        for (const std::string& wanted : columns) {
            bool found = false;
            for (size_t i = 0; i < table.columns.size(); i++) {
                if (table.columns[i].name == wanted) {
                    keepIndexes.push_back(i);
                    found = true;
                    break;
                }
            }
            if (!found)
                throw std::runtime_error("Column doesn't exist: " + wanted);
        }
    }

    // Step 2: build the result schema from those columns.
    for (size_t idx : keepIndexes)
        result.columns.push_back(table.columns[idx]);

    // Step 3: keep matching rows, copying only the selected cells.
    for (const TableRow& row : table.rows) {
        if (!rowMatches(table, row, condition))
            continue;

        TableRow outRow;
        for (size_t idx : keepIndexes)
            outRow.cells.push_back(row.cells[idx]);

        result.rows.push_back(outRow);
    }

    return result;
}

void Executor::insert(Table& table, const std::vector<TableCell>& values)
{
    if (values.size() != table.columns.size())
    {
        throw std::runtime_error("Column count doesn't match value count");
    }

    TableRow row;
    for (size_t i = 0; i < values.size(); i++)
    {
        row.cells.push_back(relativeToColumn(values[i], table.columns[i]));
    }
    table.rows.push_back(row);
}

void Executor::update(Table& table, const Condition& condition,
    const std::vector<Assignment>& assignments)
{
    // Find the index Columns Equals to needed to update their value

    std::vector<size_t> matchingColumns;

    std::vector<TableCell> ConvertedValues;

    for (const Assignment& assignment : assignments)
    {
        size_t columnIndex = findColumnIndex(table, assignment.columnName);
        matchingColumns.push_back(columnIndex);

        // to convert if the table takes int and given is float or something like this
        ConvertedValues.push_back(relativeToColumn(assignment.value, table.columns[columnIndex]));
    }

    // Now we need to check the rows achieve the condition.

    // store the index of these rows
    std::vector<size_t> matchingRowsIndex;

    for (size_t i = 0; i < table.rows.size(); i++)
    {
        if (rowMatches(table, table.rows[i], condition))
            matchingRowsIndex.push_back(i);
    }

    // access the cell index of column then update the value in the assignment
    for (size_t row : matchingRowsIndex)
    {
        for (size_t i = 0; i < matchingColumns.size();i++)
        {
            table.rows[row].cells[matchingColumns[i]] = ConvertedValues[i];
        }
    }
}

void Executor::deleteRows(Table& table, const Condition& condition)
{
    std::vector<TableRow> remaining;

    for (const TableRow& row : table.rows)
    {
        if (!rowMatches(table, row, condition)) // if doesn't match --> remain
            remaining.push_back(row);
    }

    // swap the original one with remains after deletion
    table.rows.swap(remaining);
}

void Executor::executeQuery(const Query& query, DiskManager& disk)
{
    UIManager ui;

    if (query.type == QueryType::CREATE_QUERY)
    {
        disk.createTable(query.tableName, query.schema);
    }
    if (!disk.tableExists(query.tableName))
    {
        ui.DisplayError("Table Doesn't Exist");
    }
    Table loadedTable = disk.loadTable(query.tableName);
    
    switch (query.type)
    {
    case QueryType::SELECT_QUERY:
    {
        Table selectedTable = select(loadedTable, query.condition, query.columns);
        ui.displayTable(selectedTable);
        break;
    }
    case QueryType::INSERT_QUERY:
    {
        insert(loadedTable,query.values);
        disk.saveTable(loadedTable);
        ui.DisplaySuccessMessage("Rows Added Successfully");
        break;
    }
    case QueryType::UPDATE_QUERY:
    {
        update(loadedTable, query.condition, query.assignments);
        disk.saveTable(loadedTable);
        ui.DisplaySuccessMessage("Rows Updated Successfully");
        break;
    }
    case QueryType::DELETE_QUERY:
    {
        deleteRows(loadedTable, query.condition);
        disk.saveTable(loadedTable);
        ui.DisplaySuccessMessage("Rows Deleted Successfully");
        break;
    }
    default :
        throw std::runtime_error("UnDefined Query Type");
    }
}
