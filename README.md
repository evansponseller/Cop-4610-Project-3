# FAT32 File System Utility

A user-space C shell that reads and modifies a FAT32 file-system image. Parts 1
and 2 mount the image, parse its boot sector, provide a shell prompt, and allow
users to inspect and navigate directories.

## Group Members

- **John Doe**: jd19@fsu.edu
- **Jane Smith**: js19@fsu.edu
- **Alex Brown**: ab19@fsu.edu

## Division of Labor

### Part 1: Mounting the Image

- **Responsibilities**: Mount the image, parse the FAT32 boot sector, and
  implement the shell, `info`, and `exit`
- **Assigned to**: John Doe

### Part 2: Navigation

- **Responsibilities**: Traverse directory cluster chains and implement `ls`,
  `cd`, current-directory state, and path-aware prompts
- **Assigned to**: Jane Smith

### Part 3: Create

- **Responsibilities**: [Description]
- **Assigned to**: Alex Brown

### Part 4: Read

- **Responsibilities**: [Description]
- **Assigned to**: Alex Brown, Jane Smith

### Part 5: Update

- **Responsibilities**: [Description]
- **Assigned to**: Alex Brown, Jane Smith

### Part 6: Delete

- **Responsibilities**: [Description]
- **Assigned to**: Jane Smith

### Extra Credit

- **Responsibilities**: [Description]
- **Assigned to**: Alex Brown

## File Listing

```
filesys/
├── include/
│   ├── directory.h
│   ├── fat32.h
│   └── lexer.h
├── src/
│   ├── directory.c
│   ├── fat32.c
│   ├── lexer.c
│   └── main.c
├── bin/
│   └── filesys
├── obj/
├── README.md
└── Makefile
```

## How to Compile & Execute

### Requirements

- GCC with C99 support
- GNU Make
- A FAT32 image file

### Compilation

```bash
make
```

This creates `bin/filesys`.

### Execution

```bash
./bin/filesys fat32.img
```

The Makefile also provides:

```bash
make run IMAGE=fat32.img
```

Parts 1 and 2 support these shell commands:

```text
info
ls
cd DIRNAME
exit
```

## Bugs

- Parts 3 through 6 are not implemented yet.

## Extra Credit

- **Extra Credit 1**: [Extra Credit Option]
- **Extra Credit 2**: [Extra Credit Option]
- **Extra Credit 3**: [Extra Credit Option]

## Considerations

[Description]
