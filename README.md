# IOS – Project 2: Roller Coaster (synchronization)

Implementation of the “Roller Coaster” task in C using processes, shared memory, and POSIX semaphores. The program simulates a dispatcher, carts, and visitors that synchronize during boarding, the ride, and leaving. All actions are logged to `proj2.out` with a global action counter.

## Requirements

- POSIX environment (Linux/Unix)
- `make`, `gcc` (C99/GNU99)

## Build

You can build project by running following command
```bash
make
```

This produces the `proj2` binary in the same directory.

## Run

```bash
./proj2 V N K TV TN O
```

Parameters:

- `V` – number of carts, `0 < V < 10`
- `N` – number of visitors, `0 < N < 10000`
- `K` – cart capacity, `4 <= K <= 40`
- `TV` – cart ride time in µs, `0 <= TV <= 1000`
- `TN` – max visitor arrival time in µs, `0 <= TN <= 1000`
- `O` – minimum cart departure spacing in µs, `0 < O <= 100`

Example:

```bash
./proj2 2 10 4 10 10 10
```

## Output

The program writes the log to `proj2.out` (in the current directory). Each line has the form:

```
A: <process>: <action>
```

`A` is the global action number. Example actions:

- `D: started`, `D: next cart`, `D: closing`
- `V id: started`, `V id: boarding started`, `V id: boarding complete`,
  `V id: leaving started`, `V id: leaving complete`, `V id: closed`
- `N id: started`, `N id: queue`, `N id: boarding`, `N id: leaving`
- 
