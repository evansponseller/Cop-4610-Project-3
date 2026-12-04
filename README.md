# FAT32 File System Utility

A user-space shell written in C that mounts a FAT32 file-system image and
lets the user inspect and modify it with basic commands (`ls`, `cd`, `mkdir`,
`creat`, `open`, `read`, `write`, `mv`, `rm`, `rmdir`, and more) without
corrupting the image.

## Group Members

Group 40

- **Cody Cintron**: crc24c@fsu.edu
- **Jaime Flandes**: jmf23p@fsu.edu
- **Evan Sponseller**: ets24a@fsu.edu

## Division of Labor

### Planned (submitted before the project)

| Part | Assigned to |
| --- | --- |
| Part 1: Mounting the Image | Evan Sponseller, Cody Cintron |
| Part 2: Navigation | Evan Sponseller, Jaime Flandes |
| Part 3: Create | Jaime Flandes, Cody Cintron |
| Part 4: Read | Evan Sponseller, Cody Cintron |
| Part 5: Update | Evan Sponseller, Jaime Flandes |
| Part 6: Delete | Jaime Flandes, Cody Cintron |

### Actual (after the project)

#### Part 1: Mounting the Image

- **Responsibilities**: Open the image from `argv[1]`, parse and validate the
  boot sector, calculate the FAT32 geometry, run the shell loop and prompt,
  and implement `info` and `exit`
- **Completed by**: Cody Cintron (implementation), Jaime Flandes (output
  wording fixes)

#### Part 2: Navigation

- **Responsibilities**: Walk directory cluster chains, skip deleted, long-name,
  and volume-label entries, and implement `ls`, `cd`, and the path-aware prompt
- **Completed by**: Cody Cintron (implementation), Jaime Flandes (output
  wording fixes)

#### Part 3: Create

- **Responsibilities**: FAT write helpers (find, allocate, and link clusters
  in every FAT copy), directory slot search and directory growth, and the
  `mkdir` and `creat` commands
- **Completed by**: Evan Sponseller

#### Part 4: Read

- **Responsibilities**: Open-file table and the `open`, `close`, `lsof`,
  `lseek`, and `read` commands
- **Completed by**: Jaime Flandes

#### Part 5: Update

- **Responsibilities**: Quoted-string tokenizing, the `write` command
  (cluster-chain extension and directory-entry updates), and the `mv` command
  (rename and move into a directory)
- **Completed by**: Evan Sponseller

#### Part 6: Delete

- **Responsibilities**: Freeing cluster chains, deleting directory entries
  along with their long-name parts, and the `rm` and `rmdir` commands
- **Completed by**: Evan Sponseller

#### Project Setup and Planning

- **Responsibilities**: Repository creation, starter files, implementation
  plan (`PLAN.md`), and Makefile
- **Completed by**: Evan Sponseller (repository), Cody Cintron (starter files,
  plan, and Makefile)

## File Listing

```
Cop-4610-Project-3/
├── include/
│   ├── commands.h      # mkdir, creat, rm, rmdir, mv, and write commands
│   ├── directory.h     # directory entry parsing, searching, and editing
│   ├── fat32.h         # boot sector, FAT table, and cluster helpers
│   ├── lexer.h         # input reading and tokenizing
│   └── open_files.h    # open-file table, open, close, lsof, lseek, read
├── src/
│   ├── commands.c
│   ├── directory.c
│   ├── fat32.c
│   ├── lexer.c
│   ├── main.c          # shell loop, prompt, info, ls, cd, and dispatch
│   └── open_files.c
├── bin/                # created by make (not committed)
│   └── filesys
├── obj/                # created by make (not committed)
├── Makefile
├── PLAN.md
└── README.md
```

## How to Compile & Execute

### Requirements

- GCC with C99 support
- GNU Make
- A FAT32 image file (for example `fat32.img`)

### Compilation

```bash
make
```

This creates the executable `bin/filesys`. Use `make clean` to remove the
object files and the executable.

### Execution

```bash
./bin/filesys fat32.img
```

or

```bash
make run IMAGE=fat32.img
```

The program modifies the image in place, so test on a copy of the original
image. The prompt shows the image name and the current path, for example
`fat32.img/GREEN/>`.

### Commands

| Command | Description |
| --- | --- |
| `info` | Print boot sector information |
| `exit` | Close the image and quit |
| `ls` | List the entries in the current directory |
| `cd DIRNAME` | Change the current directory |
| `mkdir DIRNAME` | Create a directory |
| `creat FILENAME` | Create an empty file |
| `open FILENAME FLAGS` | Open a file with `-r`, `-w`, `-rw`, or `-wr` |
| `close FILENAME` | Close an open file |
| `lsof` | List open files with index, name, mode, offset, and path |
| `lseek FILENAME OFFSET` | Set the offset of an open file |
| `read FILENAME SIZE` | Read up to SIZE bytes from the file offset |
| `write FILENAME "STRING"` | Write STRING at the file offset, growing the file |
| `mv SOURCE DEST` | Move SOURCE into directory DEST, or rename it to DEST |
| `rm FILENAME` | Delete a closed file and free its clusters |
| `rmdir DIRNAME` | Delete an empty directory and free its cluster |

## Testing

Changes were checked on copies of the provided image by running command
sequences, then verifying the image with `fsck.fat -n` and by reading the
changed directory and FAT entries. The program was also built and run on
linprog.

## Bugs

- No known bugs.

## Considerations

- Only short (8.3) names are created. Long-name entries in the image are
  skipped when listing. When an entry is removed, renamed, or moved, its
  long-name entries are deleted so the image stays consistent.
- Names are matched case-insensitively and stored in uppercase.
- Every FAT copy is updated when clusters are allocated or freed, and the
  FSInfo free-cluster count is kept up to date.
- `write` writes exactly the quoted text with no trailing newline. The text
  cannot contain a double quote character.
- `mv` renames SOURCE when DEST does not exist in the current directory, and
  moves SOURCE into DEST when DEST is a directory (including `..`). A moved
  directory has its `..` entry updated to point at its new parent.
- An empty file has no data cluster until its first write.
