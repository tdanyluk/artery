# Coding guidelines

They are for the code we write: `app/`, `test/`, `icon/` and the scripts in this folder.
They do not apply to `engine/`, which is Blood Browser's code: changes there follow the style of the file around them and stay small.

If something is missing or you need more info ask me!
Always write readable and performant code.
Function length max 20-30 lines, file length may 300-400 lines.
Use git branch names that make sense.
Clean up already merged branches.

You can do bugs in batches (related parts together).
Keep the testing pipeline fast and updated.
Don't use WSL.
After batches rebuild the Windows binary for me.
Develop and build locally not in CI - don't worry about that.

Use the capabilities of the PC, you can try speeded up rendering, parallelism, etc.
But also test a bit with normal speed and one app at a time.

When I give you instructions, write them up to TODO.
If it sounds like an urgent bug, write to the front, otherwise to the end.

You can start parallel workers with git worktree, for relatively independent batches.
But then you have to synchronize testing and merge.
Use git worktree to avoid clash with other processes.

Now you can use full res images in testing if needed.
Show me demo images of each batch.
Close programs after testing them.
