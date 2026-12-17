[README.md](https://github.com/user-attachments/files/36520045/README.md)
# Mini SQL Database Engine

A lightweight SQL-style database engine implemented in **C++**. The project demonstrates how a database system processes queries using a tokenizer, parser, custom data structures, query execution strategies, and file-based persistence. It runs as an interactive command-line application and does not require an external MySQL server.

## Features

- Create and drop tables; inspect tables with `SHOW TABLES` and `DESCRIBE`.
- Insert, select, update, and delete records.
- Support for `INT`, `FLOAT`, and `TEXT` values.
- Filter records with `WHERE`, including comparison operators and combined `AND` / `OR` conditions.
- Sort results with `ORDER BY` and restrict output with `LIMIT`.
- Aggregate queries: `COUNT`, `SUM`, `AVG`, `MIN`, and `MAX`.
- Primary-key lookup and optional indexes for range queries.
- `EXPLAIN` to display the selected query plan.
- `ROLLBACK` to undo the most recent data-changing command.
- Save and reload database data using a local file.
- Built-in benchmark command for comparing query execution approaches.

## Data Structures Used

| Data structure | Purpose |
|---|---|
| Queue | Holds tokens produced during tokenization. |
| Stack | Supports expression parsing and undo history. |
| Doubly linked list | Stores table rows. |
| Hash table | Stores the table catalog and supports primary-key lookup. |
| AVL tree | Supports indexed range searches. |
| Heap | Supports efficient `ORDER BY ... LIMIT` processing. |

## Project Files

| File | Description |
|---|---|
| `main.cpp` | Starts the interactive SQL shell and processes user input. |
| `Tokenizer.h` | Splits SQL input into tokens. |
| `Parser.h` | Parses tokens and creates statement representations. |
| `Database.h` | Executes statements, manages tables, indexes, persistence, and benchmarks. |
| `Value.h` | Represents and compares `INT`, `FLOAT`, and `TEXT` values. |
| `Queue.h` | Queue implementation used by the tokenizer. |
| `Stack.h` | Stack implementation used by parsing and rollback. |
| `LinkedList.h` | Stores rows in a doubly linked list. |
| `HashTable.h` | Implements hash-based lookup. |
| `AVL.h` | Implements the balanced tree index. |
| `Heap.h` | Implements heap-based top-k sorting. |
| `demo.sql` | Sample SQL commands demonstrating the engine. |
| `data/` | Directory used for database storage. |

## Requirements

- A C++ compiler such as **g++**.
- No external database server or third-party library is required.

## Build and Run

Open a terminal in the project directory and compile:

```bash
g++ main.cpp -o minisql
```

Run the program:

```bash
./minisql
```

On Windows:

```powershell
g++ main.cpp -o minisql.exe
.\minisql.exe
```

Run the included demonstration script:

```bash
./minisql < demo.sql
```

On Windows PowerShell:

```powershell
Get-Content demo.sql | .\minisql.exe
```

**Important:** Run the executable from the project directory so the relative `data/` folder is available. Type `HELP` in the program to see the supported commands. Statements generally end with a semicolon (`;`).

## Example SQL

```sql
CREATE TABLE students (id INT, name TEXT, city TEXT, gpa FLOAT);

INSERT INTO students VALUES
(1, 'Ali', 'Quetta', 3.4),
(2, 'Sara', 'Karachi', 3.9);

SELECT name, gpa
FROM students
WHERE gpa > 3.0
ORDER BY gpa DESC
LIMIT 5;

UPDATE students SET gpa = 4.0 WHERE id = 1;
DELETE FROM students WHERE id = 2;
SHOW TABLES;
DESCRIBE students;
SAVE;
```

## Important Notes and Limitations

- The first column of each table is treated as its primary key.
- The implementation is a compact educational engine, not a production SQL database.
- Features such as `JOIN`, `GROUP BY`, and `NULL` are not implemented.
- Numeric values use standard C++ `int` and `float` representations as implemented in the project.
- Data is saved when `SAVE` is executed and when the program exits normally.

## Purpose

This project was developed to explore the internal working of a basic database engine, including SQL tokenization, parsing, query execution, indexing, data structures, rollback, and persistent storage.
