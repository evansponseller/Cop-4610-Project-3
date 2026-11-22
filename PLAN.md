Do not place implementation files inside Resources. Use this final layout:
COP4610Proj3/
├── include/
│ ├── commands.h
│ ├── directory.h
│ ├── fat32.h
│ ├── lexer.h
│ └── open_files.h
├── src/
│ ├── commands.c
│ ├── directory.c
│ ├── fat32.c
│ ├── lexer.c
│ ├── main.c
│ └── open_files.c
├── bin/
│ └── filesys
├── obj/
├── Resources/
├── Makefile
└── README.md
The Makefile must create bin/filesys. Do not commit bin/filesys, object files, or test image copies.
Coding approach
Use simple C concepts throughout:

- Fixed-size arrays instead of linked lists.
- A fixed array of 10 open-file records.
- Small structs for program state, directory entries, and open files.
- Loops for FAT-chain traversal instead of recursion.
- Separate helper functions for repeated calculations.
- One shared image FILE \*; do not create a separate stream for each opened FAT file.
- Standard fixed-width integer types from <stdint.h>.
- Simple little-endian read/write helpers rather than relying on compiler-specific packed structures.
- No function-pointer wrapper from the example code. Save and restore a file position directly only when necessary.
- No extra-credit commands until all required commands work.
  Every command must have its own function. Add comments only where the purpose is not clear from the code. All C comments must follow the requested style:
  //read the next fat entry
  //skip long name entries
  //restore the original file position
  Comments must use //, lowercase letters, and no punctuation. Existing uppercase and block comments in [lexer.c](C:/Users/cintr/OneDrive/Desktop/COP4610Proj3/src/lexer.c) should be replaced when that file is revised.
  Recommended implementation order
  Implement the parts in this order:

Part 1 → Part 2 → Part 4 → Part 3 → Part 5 → Part 6

Parts 1, 2, and 4 establish and test read-only traversal before any code modifies an image.
Shared foundation
Before the six parts:

- Replace the temporary main() in lexer.c with src/main.c.
- Update the lexer so quoted strings remain one argument:
  write FILE "text with spaces".
- Create one Fat32 context holding the image stream, BPB values, calculated offsets, current directory cluster, and displayed path.
- Add little-endian helpers such as read_u16_le, read_u32_le, and write_u32_le.
- Add calculations for:
  - cluster size
  - first FAT byte
  - first data-sector byte
  - cluster-to-byte offset
  - FAT-entry byte offset
  - first cluster from high and low directory-entry fields
- Add iterative FAT-chain helpers:
  - get_next_cluster
  - set_fat_entry
  - is_end_of_chain
  - find_free_cluster
  - clear_cluster
  - free_cluster_chain
- When FAT mirroring is enabled, update every FAT copy.
- Mask FAT32 values with 0x0FFFFFFF and preserve the reserved upper four bits.
  Part 1: Mounting and information
  Implement startup as:
  ./bin/filesys fat32.img
  Plan:

1. Require exactly one image argument.
2. Open the image with r+b.
3. Print an error and exit if it cannot be opened.
4. Read and validate the boot sector.
5. Initialize the current directory to BPB_RootClus.
6. Display the prompt as:
   image-name/path/>
7. Dispatch info and exit.
   info must print:

- root cluster number
- bytes per sector
- sectors per cluster
- total clusters in the data region
- entries in one FAT
- actual image size in bytes
  Use:
  root directory sectors = 0 for FAT32
  data sectors = total sectors - reserved sectors - all fat sectors
  data clusters = data sectors / sectors per cluster
  fat entries = fat size in bytes / 4
  exit must close the image and release tokenizer memory.

Acceptance tests:

- Missing argument.
- Extra argument.
- Missing image.
- Valid image.
- Compare info values against the boot sector in a hex editor.
  Part 2: Navigation
  Create a directory iterator that walks every cluster in a directory’s FAT chain and processes each 32-byte entry.

The iterator must:

- Stop at a DIR_Name[0] value of 0x00.
- Skip deleted entries beginning with 0xE5.
- Skip long-name entries with attribute 0x0F.
- Ignore volume-label entries.
- Convert the stored 8.3 name into a printable name.
- Search case-insensitively after normalizing input to uppercase.
  Implement:
- ls
  - Print every valid short-name entry.
  - Include . and .. when they exist.
  - The FAT32 root directory has no physical dot entries.
  - Continue through fragmented directory clusters.
- cd DIRNAME
  - Find the entry in the current directory.
  - Require the directory attribute.
  - Update the current cluster and displayed path.
  - Treat the .. cluster value of 0 as the root cluster.
    Test existing, missing, file, ., .., root, nested, and fragmented-directory cases.
    Part 3: Create
    Add helpers to find a reusable directory slot and extend a directory chain when the current chain has no room.

Implement:

- creat FILENAME
  - Reject duplicate names.
  - Create a 32-byte short entry.
  - Set ATTR_ARCHIVE.
  - Set file size and first cluster to 0.
  - Do not allocate a data cluster until the first write.
- mkdir DIRNAME
  - Reject duplicate names.
  - Allocate and zero one cluster.
  - Mark its FAT entry as end-of-chain.
  - Create the parent directory entry with ATTR_DIRECTORY.
  - Initialize the new cluster with . and ...
  - Set the root parent in .. to cluster 0, as required by FAT32.
    Perform validation before writing. If a later write fails, roll back the cluster allocation so the image does not retain orphaned data.
    Part 4: Open and read
    Use a fixed table:
    typedef struct {
    int used;
    char name[13];
    char path[256];
    unsigned int parent_cluster;
    long directory_entry_offset;
    unsigned int offset;
    int can_read;
    int can_write;
    } OpenFile;
    Implement:
- open FILENAME FLAG
  - Accept only -r, -w, -rw, and -wr.
  - Reject directories, duplicate opens, missing files, and a full table.
  - Choose the lowest unused index.
- close FILENAME
  - Find the file in the current directory and clear its table slot.
- lsof
  - Print index, name, mode, offset, and absolute image path.
- lseek FILENAME OFFSET
  - Require an open file.
  - Reject a negative offset or an offset beyond file size.
- read FILENAME SIZE
  - Require read permission.
  - Translate the logical offset into a cluster-chain position.
  - Read across fragmented clusters.
  - Stop at the requested size or end of file.
  - Update the stored logical offset.
    The logical offset should remain an integer in the open-file table. Do not store a second image FILE \* for every file.
    Part 5: Update
    Implement write in small stages:

1. Validate the file and write permission.
2. Locate the cluster containing the current logical offset.
3. Allocate the first cluster if the file currently has cluster 0.
4. Write up to the end of the current cluster.
5. Follow the FAT chain when another cluster exists.
6. Allocate and link a free cluster when end-of-chain is reached.
7. Update both FAT copies when required.
8. Update the directory entry’s first cluster and file size.
9. Set ATTR_ARCHIVE.
10. Update the open-file offset.
    Write exactly the quoted string. Do not automatically append a newline.

Implement mv SOURCE DESTINATION as two cases:

- If DESTINATION does not exist, rename the source entry.
- If DESTINATION is a directory, copy the directory entry into that directory and mark the original entry deleted.
  Reject missing sources, open files, destination files, name collisions, and invalid attempts to move a directory into itself or one of its descendants. When moving a directory, update its .. entry to reference the new parent.
  Part 6: Delete
  Implement a shared iterative free_cluster_chain:

1. Read the next FAT entry.
2. Save it temporarily.
3. Mark the current cluster free.
4. Repeat with the saved next cluster until end-of-chain.
   Implement:

- rm FILENAME
  - Reject missing entries, directories, and open files.
  - Free the entire FAT chain.
  - Mark the directory entry’s first byte 0xE5.
- rmdir DIRNAME
  - Reject missing entries and non-directories.
  - Scan the whole directory chain.
  - Permit only . and ...
  - Reject removal if an open-file path is inside the directory.
  - Free the directory chain and mark its parent entry deleted.
    Requirement decisions
    Where the resources differ, use these decisions:
- Use deletion marker 0xE5; the 0x5E shown in one slide is a typo.
- Recognize the full masked FAT32 end-of-chain range 0x0FFFFFF8 through 0x0FFFFFFF.
- Preserve the upper four reserved bits of FAT entries.
- Implement the required mv, with rename as one mv case.
- Do not add the slide-only size, cp, dump, or recursive removal commands.
- Do not append a newline during write.
- Keep ATTR_ARCHIVE set after creation and modification.
- Support normal 8.3 storage while enforcing the assignment’s stricter input assumptions.
  Verification and documentation
  For every destructive test, copy the original image first.

After each part:

- Build with make clean && make.
- Resolve all compiler warnings.
- Run on linprog.
- Test invalid argument counts and missing entries.
- Mount the image only after the program exits.
- Inspect changed directory entries and FAT entries with Hexedit.
- Use fsck.fat -n when available.
- Verify both FAT copies.
- Test cluster-boundary and fragmented-chain operations.
- Run Valgrind for leaks and invalid accesses.
- Confirm every source line is under 100 characters.
- Remove debugging output.
- Finish README.md with the real group members, division of labor before and after, file listing, build instructions, execution command, limitations, and test procedure.
  The current [Makefile](C:/Users/cintr/OneDrive/Desktop/COP4610Proj3/Makefile) already targets bin/filesys, but its run and clean targets should be made image-aware and safe when files do not yet exist.
