Implement the following function on paper. It must create a child process that calls execvp on the provided argument vector. If supplyChildInput is true, the parent should be able to write to supplyfd and have that data appear on the child's standard input. If ingestChildOutput is true, the child's standard output should be readable from ingestfd. Each pipe direction is independent: both, one, or neither may be requested.C++subprocess_t subprocess(char *argv[], bool supplyChildInput, bool ingestChildOutput);
Answer the following questions as part of your implementation.How many calls to pipe are required, and under what conditions is each call made?After fork, which descriptors must the child close before calling execvp, and which must the parent close? Explain what goes wrong if the parent fails to close its copy of the read end of the supply pipe.Draw the file descriptor table state (parent and child) immediately after fork but before any dup2 or close calls, assuming both supplyChildInput and ingestChildOutput are true.Process Model Short QuestionsIn the same way that each file table entry stores a refcount to note the number of descriptors referencing it, each vnode table entry stores a refcount to note the number of file table entries referencing it. When fork is called, the child's descriptor table is constructed to be a shallow clone of the parent's descriptor table. Would the reference counts in the relevant vnode entries stay the same, or would they increase? If they increase, by how much?The fork system call creates a new process with an independent address space, where the contents of the parent's address space are replicated - in a sense, memcpy'ed - into the address space of the clone. If, however, a copy-on-write implementation strategy is adopted, then both parent and child share the same address space and only start to piecemeal split into two independent address spaces as one process makes changes that shouldn't be reflected in the other. In general, most operating systems adopt a copy-on-write approach, even though it's more difficult to implement. Given how we've seen fork used in class so far, why does the copy-on-write approach make more sense?The vfork system call has the same effect as fork, except that the child process created by vfork cannot modify any variables whatsoever, and the child process must either lead to a call to _exit (a special form of exit) or one of the exec* functions (e.g. execvp, execlp, execve, etc). vfork can be used instead of fork to boost the performance of time- and resource-sensitive applications, because it doesn't create a new virtual address space for the child until execvp is called. Explain why the implementation of vfork (as opposed to fork) necessarily suspends the parent process until the child process has either terminated or called one of the exec* functions.Incorrect Output File RedirectionThe publish user program below takes an arbitrary number of filenames as arguments and attempts to publish the date and time (via the date executable that ships with all versions of Unix and Linux). publish is built from the following source:C++static void publish(const char *name) {
    printf("Publishing date and time to file named \\"%s\\".\\n", name);
    int outfile = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    dup2(outfile, STDOUT_FILENO);
    close(outfile);
    if (fork() > 0) return;
    char *argv[] = { "date", NULL };
    execvp(argv[0], argv);
}

int main(int argc, char *argv[]) {
    for (size_t i = 1; i < argc; i++) publish(argv[i]);
    return 0;
}
Someone with a fractured understanding of processes, descriptors, and dup2 might expect the program to have printed something like this:Bash$ ./publish one two three four
Publishing date and time to file named "one".
Publishing date and time to file named "two".
Publishing date and time to file named "three".
Publishing date and time to file named "four".
However, that's not what happens. Questions:What text is actually printed to standard output?What do each of the four files contain?How should the program be rewritten so that it works as intended?Parallel MergesortConsider the following implementation of merge sort. It launches 128 peer processes to cooperatively sort an array of 128 randomly generated numbers:C++#include "memory.h"
#include <cstdlib>
#include <cassert>
#include <algorithm>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <iostream>
#include <iomanip>

using namespace std;

static bool shouldKeepMerging(size_t start, size_t reach, size_t length) {
    return start % reach == 0 && reach <= length;
}

static void repeatedlyMerge(int numbers[], size_t length, size_t start) {
    int *base = numbers + start;
    for (size_t reach = 2; shouldKeepMerging(start, reach, length); reach *= 2) {
        raise(SIGSTOP);
        inplace_merge(base, base + reach/2, base + reach);
    }
    exit(0);
}

static void createMergers(int numbers[], pid_t workers[], size_t length) {
    for (size_t start = 0; start < length; start++) {
        workers[start] = fork();
        if (workers[start] == 0) {
            repeatedlyMerge(numbers, length, start);
        }
    }
}

static void orchestrateMergers(int numbers[], pid_t workers[], size_t length) {
    size_t step = 1;
    while (step <= length) {
        for (size_t start = 0; start < length; start += step)
            waitpid(workers[start], NULL, WUNTRACED);
        step *= 2;
        for (size_t start = 0; start < length; start += step)
            kill(workers[start], SIGCONT);
    }
}

static void mergesort(int numbers[], size_t length) {
    pid_t workers[length];
    createMergers(numbers, workers, length);
    orchestrateMergers(numbers, workers, length);
}

static const size_t kNumElements = 128;

int main(int argc, char *argv[]) {
    for (size_t trial = 1; trial <= 10000; trial++) {
        int *numbers = createSharedArray(kNumElements);
        mergesort(numbers, kNumElements);
        bool sorted = is_sorted(numbers, numbers + kNumElements);
        cout << "\\rTrial #" << setw(5) << setfill('0') << trial << ": "
             << (sorted ? "\\033[1;34mSUCCEEDED! \\033[0m" : "\\033[1;31mFAILED! \\033[0m") << flush;
        freeSharedArray(numbers, kNumElements);
        if (!sorted) {
            cout << endl << "mergesort is \\033[1;31mBROKEN.... please fix!\\033[0m" << endl;
            return 0;
        }
    }
    cout << endl;
    return 0;
}
The above program works because the address stored in the numbers variable is cloned across the 128 fork calls, and this particular address maps to the same set of physical addresses in all 128 processes (and that's different than what usually happens). The relevant code for this behavior can be found in memory.cc:C++#include "memory.h"
#include <sys/mman.h>
#include "random-generator.h"
#include <iostream>

using namespace std;

static const unsigned int kMinValue = 100;
static const unsigned int kMaxValue = 999;

/**
 * Function: createSharedArray
 *
 * Dynamically allocates an integer array of the specified
 * length, populates each entry with a random number drawn
 * from [kMinValue, kMaxValue], and then returns the
 * base address of the array.
 *
 * Note the array isn't allocated in the heap, but in another
 * segment created specifically for the purposes of this library.
 * Furthermore, the array is set up so that one copy is shared
 * across all fork boundaries (in contrast to the deep copies
 * that normally come with fork).
 */
int* createSharedArray(size_t length) {
    int *numbers = static_cast<int *>(mmap(NULL, length * sizeof(int), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
    RandomGenerator rgen;
    for (size_t i = 0; i < length; i++)
        numbers[i] = rgen.getNextInt(kMinValue, kMaxValue);
    return numbers;
}

void freeSharedArray(int *array, size_t length) {
    munmap(array, length * sizeof(int));
}
You need to understand, what mmap does here. Also, compile the overall program (define the necessary memory.h yourself) utilizing one more file, random-generator.h:C++#include <cstdlib>
#include <time.h>

class RandomGenerator {
    // provides srandom, random (which we pretend are thread-safe)
public:
    RandomGenerator() {
        srand(time(NULL));
    }
    
    unsigned int getNextInt(unsigned int l, unsigned int h) {
        return rand() % (h - l + 1) + l;
    }

    bool getNextBool(double h) {
        int c = rand() % 10;
        if (c <= h * 10) return true;
        else return false;
    }
};
The program successfully sorts any array of length 128 by relying on 128 independent processes. Using the code above, reiterate the principle of mergesort again. Then answer the following questions:Why is the raise(SIGSTOP) line within the implementation of repeatedlyMerge necessary?When the implementation of orchestrateMergers executes the step *= 2; line the very first time, all worker processes have either terminated or self-halted. Explain why that's guaranteed.The repeatedlyMerge function relies on a reach parameter, and the orchestrateMergers function relies on a step parameter. Each of the two parameters doubles with each iteration. What are the two parameters accomplishing?Had we replaced the one use of WUNTRACED with a 0, would the overall program still correctly sort an arbitrary array of length 128? Why or why not?Had we instead replaced the one use of WUNTRACED with WUNTRACED | WNOHANG instead, would the overall program still correctly sort an arbitrary array of length 128? Why or why not?Assume the following implementation of orchestrateMergers replaces the original version. Would the overall program always successfully sort an arbitrary array of length 128? Why or why not?C++static void orchestrateMergers(int numbers[], pid_t workers[], size_t length) {
    for (size_t step = 1; step <= length; step *= 2) {
        for (size_t start = 0; start < length; start += step) {
            int status;
            waitpid(workers[start], &status, WUNTRACED);
            if (WIFSTOPPED(status)) kill(workers[start], SIGCONT);
        }
    }
}
Threads and Shared-Memory ConcurrencyShared Counter and Lost UpdatesConsider the following program, in which two threads each increment a shared global counter one million times.C++#include <thread>
#include <cstdio>

int counter = 0;

void increment() {
    for (int i = 0; i < 1000000; i++) {
        counter++;
    }
}

int main() {
    std::thread t1(increment);
    std::thread t2(increment);
    t1.join();
    t2.join();
    printf("counter = %d\\n", counter);
}
The expression counter++ compiles to three instructions: LOAD counter into a register, ADD 1, STORE the result back.What is the maximum value counter can hold at the end of the program? Justify briefly.What is the minimum value counter can hold at the end of the program? Construct a concrete interleaving of the three-instruction sequences from two threads that produces this minimum, showing register and memory state at each step.Provide the minimal code change that guarantees counter = 2000000 at the end, using std::mutex.Storage Classes and thread_localConsider the following function, invoked by N threads concurrently.C++int g = 0; // file-scope global
thread_local int tl = 0; // thread-local

void worker() {
    static int s = 0; // function-local static
    int a = 0; // automatic local
    g++; tl++; s++; a++;
}
For each of the four variables (g, tl, s, a), state:How many instances exist when N threads are running concurrently.Whether the variable is shared across threads or private to a single thread.Whether accesses from multiple threads constitute a data race (assuming no synchronization).SignalsBlocked Signals and Pending DeliveryConsider the following program.C++#include <signal.h>
#include <stdio.h>
#include <unistd.h>

volatile sig_atomic_t count = 0;

void handler(int sig) { count++; }

int main() {
    struct sigaction sa;
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = handler;
    sa.sa_flags = SA_RESTART;
    sigaction(SIGUSR1, &sa, NULL);

    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    sigprocmask(SIG_BLOCK, &mask, NULL); // block SIGUSR1

    for (int i = 0; i < 5; i++)
        raise(SIGUSR1); // send SIGUSR1 five times

    sigprocmask(SIG_UNBLOCK, &mask, NULL); // unblock SIGUSR1
    printf("count = %d\\n", count);
    return 0;
}
How many times is the handler invoked? Explain, citing the POSIX signal queuing semantics.If SA_RESTART is removed from sa_flags, under what circumstances would a blocking system call (e.g., read) return -1 with errno == EINTR?Repairing an Unsafe Signal HandlerThe following signal handler is intended to log a graceful-shutdown message and set a flag for the main loop to observe.C++#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

bool shutdown_requested = false;

void handle_sigterm(int sig) {
    printf("Received SIGTERM, shutting down.\\n");
    shutdown_requested = true;
}
Identify every operation in the handler that violates async-signal-safety requirements and explain why.Rewrite the handler so that it is correct, using the flag pattern. State the type and qualifier required for the flag variable.SynchronizationTwo-Lock Deadlock and Coffman ConditionsTwo threads execute the following code concurrently.C++pthread_mutex_t A = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t B = PTHREAD_MUTEX_INITIALIZER;

// Thread 1:
pthread_mutex_lock(&A);
pthread_mutex_lock(&B);
/* critical section */
pthread_mutex_unlock(&B);
pthread_mutex_unlock(&A);

// Thread 2:
pthread_mutex_lock(&B);
pthread_mutex_lock(&A);
/* critical section */
pthread_mutex_unlock(&A);
pthread_mutex_unlock(&B);
Exhibit a concrete schedule (naming thread, operation, and resulting state at each step) that leads to deadlock.Draw the wait-for graph at the deadlocked state.Enumerate all four Coffman conditions (Coffman et al., 1971) and verify that each holds in this scenario.Propose one minimal change to the code that prevents deadlock. State which Coffman condition your change breaks.Fix Note: T2 (T1 needs B, held by T2). T2-waits-for-> T1 (T2 needs A, held by T1). A cycle exists.Coffman conditions:Mutual exclusion: each mutex is held by at most one thread.Hold and wait: each thread holds one mutex while requesting the other.No preemption: a held mutex cannot be forcibly taken from a thread.Circular wait: T1 -> T2 -> T1 forms a cycle.Fix: impose a global lock-acquisition order, e.g. always acquire A before B. Thread 2 changes to lock(&A); lock(&B);. This breaks the circular-wait condition.Why while, Not if, Around pthread_cond_waitConsider a bounded buffer with one producer and two consumers sharing a single condition variable not_empty. A consumer uses the following incorrect code.C++pthread_mutex_lock(&lock);
if (count == 0)
    pthread_cond_wait(&not_empty, &lock);
int item = buffer[out];
out = (out + 1) % CAPACITY;
count--;
pthread_mutex_unlock(&lock);
Construct a concrete schedule involving one producer and two consumers (C1, C2) in which consumer C1 removes an item from an empty buffer, corrupting the data structure.What is the minimal fix? Explain why it is a consequence of Mesa semantics (Lampson and Redell, 1980) rather than a defensive-programming convention.Condition Variables, Mutexes, and SemaphoresFor each of the following synchronization requirements, state which primitive (mutex, condition variable paired with a mutex, or counting semaphore) is the most appropriate choice, and justify in one or two sentences.Ensuring that at most one thread modifies a shared hash map at a time.A worker thread that must sleep until a shared queue becomes non-empty.Limiting the number of concurrent connections to a server to at most k.A child thread that must signal a parent thread exactly once upon completion of an initialization phase.Parallel PerformanceAmdahl's LawA program executes in 100 seconds on a single processor. Profiling reveals that 20% of the execution time is spent in inherently sequential code (I/O, initialization, serial data-structure updates), and the remaining 80% is perfectly parallelisable.Compute the theoretical speedup under Amdahl's law for P=4, P=8, and P->∞ processors.What is the maximum serial fraction s that still permits at least 10x speedup with an unbounded number of processors?A colleague proposes replacing the serial I/O phase (currently 10 seconds) with an asynchronous implementation that reduces it to 2 seconds. Recompute the serial fraction and the new maximum speedup with P->∞.ImplementationImportantThe (overall) text and the associated code is a blatant copy of CS110 Assignment 4. Read through the complete assignment first before starting to code.WarningThis assignment is designed to work smoothly only on linux-alike Operating Systems (not Mac OSX!).The starter code implements a rudimentary read-eval-print loop (REPL), and the requirement for you is to add to it to build out your very own shell program. It's definitely worth make-ing the starter code and playing with the compilation product to see what it already does. You should know your way around a shell before implementing your own. You are probably familiar with the following things in whatever shell you're normally presented with when you log into a linux machine:You can create a pipeline of processes with the pipe (|) operator. If you want to see how many files you have whose names contain "vector", for instance, you can do this:ls -l | grep vector | wc -lThe output of the first process is piped to the stdin of the second, and the output of the second process is piped to the stdin of the third.You can run a command in the background by adding a trailing ampersand (&):sleep 5 &The shell will immediately print a prompt, not waiting for that command to finish. However, it keeps track of the child processes' state in order to maintain a job list (which you can see by typing jobs).You can interrupt a foreground job by pressing ctrl-c. Usually, though not always, ctrl-c kills the process.You can suspend a foreground job by pressing ctrl-z. This sends SIGTSTP to all foreground processes, temporarily stopping them until they're sent SIGCONT. To resume the last suspended process, you can type fg in your shell (or bg to continue the process, but relegate it to the background).Learning GoalsTo further advance your multiprocessing system calls understanding e.g. fork, waitpid, execvp, enabling the management of an arbitrary number of processes executing different programs.Improve your grasp of interprocess communication and file I/O mechanisms, including pipes, pipelines, file redirection, and system calls like, pipe2, open, and dup2.Develop practical experience handling signals common to multiprocessing environments - specifically, SIGCHLD, SIGINT, and SIGTSTP.To synchronously manage signal delivery via sigwait and inline signal handlers.Builtin lash CommandsYour shell needs to support a collection of builtin commands that should execute without creating any new processes. The builtins are:quit, which exits the shell and abandons any jobs that were still running. If there are any extraneous arguments after the quit, just ignore them.exit, which does the same thing as quit. Extraneous arguments? Just ignore them.fg, which prompts a stopped job to continue in the foreground or brings a running background job into the foreground. fg takes a single job number (e.g. fg 3). If the provided argument isn't a number, there's no such job with that number, or the number of arguments isn't correct, then throw an LASHException around an actionable error message and allow your shell to carry on as if you never typed anything.bg, which prompts a stopped job to continue in the background. bg takes a single job number (e.g. bg 3). If the provided argument isn't a number, there's no such job with that number, or the number of arguments isn't correct, then throw an LASHException around an actionable error message and allow your shell to carry on as if you never typed anything.slay, which is used to terminate a single process (which may have many sibling processes as part of a larger pipeline). slay takes either one or two numeric arguments. If only one number is provided, it's assumed to be the pid of the process to be killed. If two numbers are provided, the first number is assumed to be the job number, and the second is assumed to be a process index within the job. So, slay 12345 would terminate (in the SIGKILL sense of terminate) the process with pid 12345. slay 2 0 would terminate the first process in the pipeline making up job 2. slay 13 8 would terminate the 9th process in the pipeline of processes making up job 13. If there are any issues (e.g., the arguments aren't numbers, or they are numbers but identify some nonexistent process, or the argument count is incorrect), then throw an LASHException around an actionable error message and allow your shell to carry on as if you never typed anything.halt, which has nearly the same story as slay, except that its one or two numeric arguments identify a single process that should be halted (but not terminated) if it isn't already stopped. If it's already stopped, then don't do anything and just return.cont, which has the same story as slay and halt, except that its one or two numeric arguments identify a single process that should continue if it isn't already running. If it's already running, then don't do anything and just return. When you prompt a single process to continue, you're asking that it do so in the background.jobs, which prints the job list to the console. If there are any additional arguments, then just ignore them.quit, exit, and jobs are already implemented for you. You're responsible for implementing the others and ensuring the global job list is appropriately updated.Getting StartedInspect the lash.cc file in the repository. This is the only file you should need to modify. The core main function you're provided looks like this:C++int main(int argc, char *argv[]) {
    pid_t lashpid = getpid();
    installSignalHandlers();
    rlinit(argc, argv); // configures lash-readline library so readline works properly

    while (true) {
        string line;
        if (!readline(line)) break;
        if (line.empty()) continue;
        try {
            pipeline p(line);
            bool builtin = handleBuiltin(p);
            if (!builtin) createJob(p); // createJob is initially defined as a wrapper around
        } catch (const LASHException& e) {
            cerr << e.what() << endl;
            if (getpid() != lashpid) exit(0); // if exception is thrown from child process, ki
        }
    }
    return 0;
}
The readline function prompts the user to enter a command and a pipeline record is constructed around it. readline and pipeline are implemented via a suite of files in the lash-parser subdirectory, and for the most part you can ignore those implementations. You should, however, be familiar with the type definitions of the command and pipeline types, though:C++const size_t kMaxCommandLength = 32;
const size_t kMaxArguments = 32;

struct command {
    char command[kMaxCommandLength + 1]; // '\\0' terminated
    char *tokens[kMaxArguments + 1];     // NULL-terminated array, C strings are all '\\0' terminated
};

struct pipeline {
    std::string input;                   // empty if no input redirection file to first command
    std::string output;                  // empty if no output redirection file from last command
    std::vector<command> commands;
    bool background;
    pipeline(const std::string& str);
    ~pipeline();
};
Check out what the initial version of lash is capable of before you add any new code.MilestonesThe best approach to implementing anything this complex is to invent a collection of milestones that advance you toward your final goal. Never introduce more than a few lines of code before compiling and confirming that the lines you added do what you expect. View everything you add as a slight perturbation to a working system that slowly evolves into the final product. Try to understand every single line you add, why it's needed, and why it belongs where you put it. Here is a sequence of milestones you should work through:Descend into the lash-parser directory, read through the lash-readline.h and lash-parse.h header files for data type definitions and function/method prototypes, type make, and play with the lash-parse-test to gain a sense of what readline and the pipeline constructor do for you. In general, the readline function is like getline, except that you can use your up and down arrows to scroll through your history of inputs!!!. The pipeline record defines a bunch of fields that store all of the various commands that chain together to form a pipeline. For example, the text cat < /usr/include/stdio.h | wc > output.txt would be split into two commands—one for the cat and a second for the wc—and populate the vector<command> in the pipeline with information about each of them. The input and output fields would each be nonempty, and the background field would be false.Get a pipeline of just one command (e.g. sleep 5) to run in the foreground until it's finished. Rely on a call to waitpid to stall lash until the foreground job finishes. Ignore the job list, ignore the SIGCHLD handler, don't worry about background jobs, pipelining, or redirection. Don't worry about programs like emacs just yet. Focus on these executables instead: ls, date, sleep, as their execution is well understood and predictable.Establish the process group ID of the job to be the PID of the process by investigating the setpgid system call. When you run lash from the standard Unix shell, note that lash is running in the foreground. If your shell then creates a child process, by default that child will also be a member of the foreground process group as well, and you don't want that. Since typing ctrl-c sends a SIGINT to every process in the foreground group, typing ctrl-c will send a SIGINT to your shell, as well as to every process that your shell created, and you don't want that. The notion of a group ID isn't all that important yet, because at the moment, a process group consists of only one process. But we'll eventually be dealing with jobs comprised of many processes in a pipeline, and we'll want a single process group id to represent all of them.Read through lash-job-list.h, lash-job.h, and lash-process.h to learn how to add a new foreground job to the job list, and how to add a process to that job. Add code that does exactly that to the lash.cc file, right after you successfully fork off a new process. After your waitpid call returns, remove the job from the job list. If it helps, inline cout << joblist; lines in strategically chosen locations to confirm your new job is being added after fork and being removed after waitpid.Implement the SIGCHLD handler to reap the resources of a foreground process after it exits, and suspend lash's main thread of execution using a sigset_t, sigprocmask, sigsuspend, and related functions until an examination of the job list proves that the foreground job is no longer the foreground job. Your call to waitpid should be moved into the SIGCHLD handler and that should be the only place in your entire solution with a waitpid call.Install functions to activate ctrl-z and ctrl-c on your keyboard to stop and kill the foreground process instead of the shell itself. If, for instance, a sleep 500 is running as the foreground, you may want to kill the process by pressing ctrl-c. When you press ctrl-c, the OS sends a SIGINT to your shell, which unless handled will terminate your shell. If, however, you install a function to handle SIGINT, then that handler can (and should) forward the SIGINT on to the foreground job, should one exist. The story for ctrl-z is similar, except ctrl-z prompts the OS to send your shell a SIGTSTP. If you install a custom handler to intercept a SIGTSTP, you can forward the SIGTSTP on to the foreground job, should one exist. In these cases, the kill function will contribute to your implementation of both of these handlers.Implement the fg builtin, which takes a stopped process - stopped presumably because it was running in the foreground at the time you pressed ctrl-z and prompts it to continue, or it takes a process running in the background and brings it into the foreground. The fg builtin takes job number, translates that job number to a process group ID, and, if necessary, forwards a SIGCONT on to the process group via a call to kill(-groupID, SIGCONT). Right now, process groups consist of just one process, but once you start to support pipelines (e.g. cat words.txt | sort | uniq | wc -l), you'll want fg to bring the entire job into the foreground, and if all relevant processes are part of the same process group, you can achieve this with a single kill call. Of course, if the argument passed to fg isn't a number, or it is but it doesn't identify a real job, then you should throw an LASHException that's wrapped around a clear error message saying so.Update the SIGCHLD handler to detect state changes in all processes under lash's jurisdiction. Processes can exit gracefully, exit abnormally because of some signal, or be terminated by ctrl-c. Processes can halt because of a signal or a ctrl-z. And processes can continue because of a signal or an fg builtin. The job list needs to remain in sync with the state of your shell's world, and waitpid is the perfect function to tell you about changes. You're already familiar with WNOHANG, WUNTRACED, WIFEXITED, WEXITSTATUS, etc. Read through waitpid's man page to get word on some Linux-specific flags and macros that tell you about processes that have started executing again. Buzzwords include WCONTINUED and WIFCONTINUED, so read up on those.Add support for background jobs. The pipeline constructor already searches for trailing &'s and records whether or not the pipeline should be run in the background. If it does, then you still add information about the job to the job list, but you immediately come back to the shell prompt without waiting.Add support for slay, halt, cont (the process-oriented commands) and bg (which prompts all processes in a single job to continue in the background), and use some of the sample user programs included in your repo (int, fpe, tstp, spin, split) to test all of these.The following are additional milestones you need to hit on your way to a fully functional lash. Each of these bullet points represents something larger.Add support for foreground jobs whose leading process (e.g. cat, more, emacs, vi, and other executables requiring elaborate control of the console) requires control of the terminal. You should investigate the tcsetpgrp function as a way of transferring terminal control to a process group, and update your solution to always call it, even if it fails. If tcsetpgrp(STDIN_FILENO, pgid) succeeds, then it'll return 0. If it fails with a return value of -1 but it sets errno to ENOTTY, that just means that your lash instance didn't have control of the terminal or the authority to donate it to another process group. If it fails with a different errno value, then that's a more serious problem that should be identified via an LASHException. If lash succeeds to transferring control to the foreground process group, then lash should take control back when that group falls out of the foreground (perhaps because it exits, or it stops, or something else).Add support for pipelines consisting of two processes (i.e. binary pipelines, e.g. cat /usr/include/stdio.h | wc). Make sure that the standard output of the first is piped to the standard input of the second, and that each of the two processes are part of the same process group, using a process group ID that is identical to the pid of the leading process. Do simple error checking: You can assume that all system calls succeed, with the exception of execvp, which may fail because of user error (misspelled executable name, file isn't an executable, lack of permissions, etc.). You might want to include more error checking if it helps you triage bugs, assert the truth of certain expectations during execution, and arrive at a working product more quickly. (Hint: the conduit user program in your repo starts to become useful as soon as you deal with nontrivial pipelines. Try typing echo 12345 | ./conduit --delay 1 in the standard shell to see what happens, and try to replicate the behavior in lash.)When pipelines of one and two processes work, get arbitrarily long pipeline chains to do the right thing. So, if the user types in echo 12345 | ./conduit --delay 1 | ./conduit | ./conduit, four processes are created, each with their own pid, and all in a process group whose process group id is that of the leading process (in this case, the one running echo). echo's standard out feeds the standard in of the first conduit, whose standard out feeds into the standard in of the second conduit, which pipes its output to the standard input of the last conduit, which at last prints to the console. The code needed to realize pipelines of three or more doesn't have as much in common with the binary pipeline code as one might think. There are pipe, setpgid, dup2, close, and execvp calls, but figuring out how to get one of the inner processes to redefine what STDIN_FILENO and STDOUT_FILENO are connected to is very tricky, and this trickiness doesn't present itself in the binary pipeline.Finally, add support for input and output redirection via < and > (e.g. cat < /usr/include/stdio.h | wc > output.txt). The names of input and output redirection files are surfaced by the pipeline constructor, and if there is a nonempty string in the input and/or output fields of the pipeline record, that's the signal that input redirection, output redirection, or both are needed. If the file one is writing to doesn't exist, create it, and go with 0644 (with the leading zero) as the octal constant to establish the rw-r--r-- permission. If the output file you're redirecting to already exists, then truncate it using the O_TRUNC flag. Note that input redirection always impacts where the leading process draws its input from and that output redirection influences where the caboose process publishes its output. Sometimes those two processes are the same, and sometimes they are different. Type man 2 open for information on the open system call and a reminder of what flags can be bitwise-OR'ed together for the second argument.HintsYour implementation should be in C++ unless there's no way to avoid it: You should use C++ strings unless you interface with a system call that requires C strings, use cout instead of printf, and so forth. Understand that when you redefine where STDOUT_FILENO directs its text, that impacts where printf (which you're not using) and cout (which you are) place that text.In general, your error checking should guard against user error - attempts to invoke a nonexistent executable, providing out-of-range arguments to command-line built-ins, and so forth. In some cases - as pointed out in this handout - you do need to check the return value of a system call or two, because sometimes system call failure (the air quotes are intentional) isn't really a failure at all. You may have seen situations where waitpid returns -1 even though everything was fine, and that happens with a few other system calls as well.All unused file descriptors should be closed.When creating a pipeline - whether it consists of a single process, two processes, or many, many processes - you need to ensure that all of the pipeline processes are in the same process group, but in a different process group than the lash instance is. To support this, you should investigate setpgid to see how all of the sibling processes in a pipeline can be added to a new process group whose id is the same as the pid of the leading process. So, if a pipeline consists of four processes with pids 4004, 4005, 4007, and 4008, they would all be placed in a process group with an ID of 4004. By doing this, you can send a signal to every process in a group using the kill function, where the first argument is the negative of the process group id (e.g. kill(-4004, SIGTSTP)). In order to avoid some race conditions, you should call setpgid in the parent and in each of the children. Why does the parent need to call it? Because it needs to ensure the process group exists before it advances on to add other processes in the pipeline to the same group. Why do child processes need to call it? Because if the child relies on the parent to do it, the child may execvp (and invalidate its own pid as a valid setpgid argument) before the parent gets around to it. Race conditions!!You do not need to support pipelines or redirection for any of the builtins. In principle, you should be able to, say, redirect the output of jobs to a file, or pipe the output to another process, but you don't need to worry about this in this assignment.Every time the SIGCHLD handler learns of a stopped or terminated process, it's possible the surrounding job is impacted. Investigate the LASHJobList::synchronize(LASHJob& job) method, which scrutinizes the supplied job to see if it should be removed from the job list or if it should demote itself to the background.We've defined one global variable for you (the LASHJobList called joblist). You may not declare any others unless they are constants.Make sure pipelines of multiple commands work even when the processes spawned on their behalf ignore standard in and standard out, e.g. sleep 10 | sleep 10 | sleep 10 | sleep 10 > empty-output.txt should run just fine - the entire pipeline lasts for about 10 seconds, and empty-output.txt is created or truncated and ends up being 0 bytes.When an entire pipeline is run as a background job, make sure you print out a job summary that's consistent with the following output:lash> sleep 10 | sleep 10 | sleep 10 &
[1] 27684 27685 27686
You don't need to guard against the possibility of the child process executing and exiting before the parent has a chance to add it to the job list.Optional ExtensionsAfter the core lash is working, the following five extensions deepen your understanding of systems programming. They are meant to be tackled in order since each one builds on the previous. For each extension, the boilerplate infrastructure is provided - your job is to fill in the labelled // TODO blocks. Add any new .cc files to LIB_SRC in the top-level Makefile.Extension 1: Tab CompletionA shell without tab completion is painful to use. GNU readline provides a completion API: you supply a generator function that readline calls repeatedly until it has collected all matches, then it either inserts the unique match or displays the list.When the cursor is on the first token, complete against executable names found in every directory on PATH.When the cursor is on a subsequent token, delegate to readline's built-in rl_filename_completion_function.Add the following skeleton to lash-readline.cc (after the existing #include block):C++#include <dirent.h>
#include <sys/stat.h>
#include <cstring>
#include <vector>

/**
 * Function: commandGenerator
 *
 * Generator passed to rl_completion_matches when completing the first
 * token (an executable name). state == 0 on the first call use it to
 * initialise your search. Return strdup(match) for each hit; return NULL
 * when the list is exhausted.
 * Algorithm:
 * 1. Split getenv("PATH") on ':' to get a list of directories.
 * 2. For each directory, iterate entries with opendir/readdir/closedir.
 * 3. Keep entries whose name starts with text and that pass access(fullpath, X_OK).
 */
static char *commandGenerator(const char *text, int state) {
    static std::vector<std::string> matches;
    static size_t index;
    if (state == 0) {
        matches.clear();
        index = 0;
        // TODO: populate matches
    }
    if (index < matches.size())
        return strdup(matches[index++].c_str());
    return NULL;
}

/**
 * Function: lashCompletion
 *
 * Installed as rl_attempted_completion_function. Dispatches to
 * commandGenerator for the first token, and to readline's built-in
 * filename completer for all other tokens.
 *
 * Setting rl_attempted_completion_over = 1 suppresses readline's own
 * filename fallback so we stay in control.
 */
static char **lashCompletion(const char *text, int start, int end) {
    rl_attempted_completion_over = 1;
    // TODO: return rl_completion_matches(...) with the right generator
    (void)start; (void)end;
    return NULL;
}
At the end of rlinit, install the completer:C++rl_attempted_completion_function = lashCompletion;
What you need to implement: the body of commandGenerator (PATH traversal and access check) and the dispatch logic inside lashCompletion.Extension 2: Shell Variables and exportReal shells keep an internal variable store that is distinct from - but can be promoted into - the process environment. Add the following two files and wire them in. Add lash-vars.cc to LIB_SRC in the Makefile.lash-vars.hC++/**
 * File: lash-vars.h
 *
 * Lightweight shell variable store supporting set, get, export, and
 * $VAR / ${VAR} expansion.
 */
#pragma once
#include <map>
#include <string>
#include <utility>

class LASHVars {
public:
    /**
     * set stores name value. Preserves the exported flag if already set.
     */
    void set(const std::string& name, const std::string& value);

    /**
     * get looks up name; returns true and fills value on success.
     */
    bool get(const std::string& name, std::string& value) const;

    /**
     * exportVar marks name as exported. Throws LASHException if unset.
     */
    void exportVar(const std::string& name);

    /**
     * setAndExport convenience: set + exportVar in one call.
     */
    void setAndExport(const std::string& name, const std::string& value);

    /**
     * applyToEnvironment calls setenv for every exported variable so
     * that child processes created with execvp inherit them.
     */
    void applyToEnvironment() const;

    /**
     * expand returns a copy of input with every $NAME and ${NAME}
     * reference replaced by its stored value (or if unset), consistent
     * with POSIX shell behaviour.
     */
    std::string expand(const std::string& input) const;

private:
    // name (value, exported)
    std::map<std::string, std::pair<std::string, bool>> vars;
};

// Single global instance, defined in lash-vars.cc.
extern LASHVars shellVars;
lash-vars.cc (skeleton)C++/**
 * File: lash-vars.cc
 *
 * Implements LASHVars fill in every TODO.
 */
#include "lash-vars.h"
#include "lash-exception.h"
#include <cstdlib>

using namespace std;

LASHVars shellVars;

void LASHVars::set(const string& name, const string& value) {
    // TODO: insert or update vars[name]; preserve the exported flag if present
}

bool LASHVars::get(const string& name, string& value) const {
    // TODO
    return false;
}

void LASHVars::exportVar(const string& name) {
    // TODO: throw LASHException("Variable not set: " + name) if absent
}

void LASHVars::setAndExport(const string& name, const string& value) {
    set(name, value);
    exportVar(name);
}

void LASHVars::applyToEnvironment() const {
    // TODO: for each exported variable, call setenv(name, value, 1)
}

string LASHVars::expand(const string& input) const {
    // TODO: scan input for $ followed by [A-Za-z_][A-Za-z0-9_]* or ${...}
    // and replace each occurrence with the stored value (or if unset).
    return input; // placeholder
}
Wiring into lash.cc#include "lash-vars.h" at the top.In the main REPL loop, expand the line before parsing:line = shellVars.expand(line);Before every execvp call in createJob, call shellVars.applyToEnvironment().A bare VAR=value assignment never matches any builtin name, so the pipeline dispatcher would fall through to createJob and fail. Intercept it in the main REPL loop, before constructing the pipeline, by checking whether the trimmed line matches the pattern [A-Za-z_][A-Za-z0-9_]*=:C++// before: pipeline p(line);
size_t eq = line.find('=');
if (eq != string::npos && eq > 0) {
    string name = line.substr(0, eq);
    string value = line.substr(eq + 1);
    // TODO: validate that name is a legal identifier, then:
    shellVars.set(name, value);
    continue; // skip pipeline dispatch
}
Add "export" to kSupportedBuiltins and handle the following forms in handleBuiltin (the leading command is always "export"; the argument is in tokens[0]):Argument (tokens[0])ActionVAR=valueshellVars.setAndExport(name, value)VARshellVars.exportVar(name)missing/malformedthrow LASHException with an actionable messageWhat you need to implement: all six methods in lash-vars.cc, the expand call and bare-assignment interception in the REPL loop, and the export branch in handleBuiltin.Extension 3: time BuiltinAdd a time builtin that measures and reports the resource consumption of a single foreground job:lash> time sleep 2
real    0m2.003s
user    0m0.001s
sys     0m0.001s
Wall time is measured with clock_gettime(CLOCK_MONOTONIC, ...) bracketing the job. CPU time comes from getrusage(RUSAGE_CHILDREN, ...): take a snapshot before the job and another after it exits; the difference isolates that job's cost. Add the following to lash.cc:C++#include <time.h>
#include <sys/resource.h>

struct JobTiming {
    struct timespec wallStart, wallEnd;
    struct rusage usageBefore, usageAfter;
};

/**
 * Function: toSeconds
 * Converts a struct timeval to fractional seconds.
 */
static double toSeconds(const struct timeval& tv) {
    return tv.tv_sec + tv.tv_usec / 1e6;
}

/**
 * Function: formatTime
 * Formats a duration in seconds as Mm S.MMMsec, e.g. "0m2.003s".
 */
static string formatTime(double secs) {
    int mins = static_cast<int>(secs) / 60;
    double rem = secs - mins * 60.0;
    char buf[32];
    snprintf(buf, sizeof(buf), "%dm%.3fs", mins, rem);
    return buf;
}

/**
 * Function: printTiming
 * Pretty-prints the three timing fields from t.
 * TODO: compute real, user, and sys durations and print them.
 */
static void printTiming(const JobTiming& t) {
    double real = (t.wallEnd.tv_sec - t.wallStart.tv_sec) +
                  (t.wallEnd.tv_nsec - t.wallStart.tv_nsec) / 1e9;
    // TODO: compute user and sys from the difference of usageBefore/usageAfter
    // (hint: struct rusage has ru_utime and ru_stime, both struct timeval)
    // TODO: print three lines:
    fprintf(stderr, "real\\t%s\\n", formatTime(real).c_str());
    // user and sys likewise
    (void)real;
}
What you need to implement:Fill in printTiming to compute user and sys from the rusage snapshots and format all three lines.Add "time" to kSupportedBuiltins. In handleBuiltin, when the command is time:Strip the time token to reveal the real command (throw LASHException if nothing follows).Snapshot wallStart and usageBefore.Call createJob with the stripped pipeline and wait for it to finish.Snapshot wallEnd and usageAfter.Call printTiming.Extension 4: strace-liteAdd a strace builtin that runs a single command under ptrace supervision, printing each Linux system call the child makes:lash> strace /bin/echo hello
execve(...) = 0
brk(NULL) = ...
write(1, "hello\\n", 6) = 6
exit_group(0) = ?
Warning: ptrace is Linux-only. This extension will not compile or run on macOS.The mechanism: the child calls ptrace(PTRACE_TRACEME, ...) before execvp, which causes the kernel to stop the child at every syscall boundary. The parent alternately resumes the child with PTRACE_SYSCALL and calls waitpid; each stop is either a syscall-entry stop or a syscall-exit stop. On x86-64, struct user_regs_struct (from <sys/user.h>) exposes orig_rax (the syscall number, valid at both stops) and rax (the return value, valid only at the exit stop). Add both files below and add lash-strace.cc to LIB_SRC.lash-strace.hC++/**
 * File: lash-strace.h
 *
 * straceChild() call in the child before execvp.
 * straceParent(pid) call in the parent; drives the trace loop.
 */
#pragma once
#include <sys/types.h>

void straceChild();
void straceParent(pid_t child);
lash-strace.cc (skeleton)C++/**
 * File: lash-strace.cc
 *
 * Lightweight strace using ptrace. x86-64 Linux only.
 */
#include "lash-strace.h"
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <syscall.h>
#include <iostream>

using namespace std;

// Syscall name table provided, do not modify.
static const char *syscallName(long num) {
    static const char *names[] = {
        "read", "write", "open", "close", "stat", "fstat", "lstat", "poll", "lseek",
        "mmap", "mprotect", "munmap", "brk", "rt_sigaction", "rt_sigprocmask",
        "rt_sigreturn", "ioctl", "pread64", "pwrite64", "readv", "writev", "access",
        "pipe", "select", "sched_yield", "mremap", "msync", "mincore", "madvise",
        "shmget", "shmat", "shmctl", "dup", "dup2", "pause", "nanosleep", "getitimer",
        "alarm", "setitimer", "getpid", "sendfile", "socket", "connect", "accept",
        "sendto", "recvfrom", "sendmsg", "recvmsg", "shutdown", "bind", "listen",
        "getsockname", "getpeername", "socketpair", "setsockopt", "getsockopt",
        "clone", "fork", "vfork", "execve", "exit", "wait4", "kill", "uname",
        "semget", "semop", "semctl", "shmdt", "msgget","msgsnd", "msgrcv","msgctl",
        "fcntl", "flock", "fsync", "fdatasync", "truncate", "ftruncate", "getdents",
        "getcwd", "chdir", "fchdir", "rename", "mkdir", "rmdir", "creat", "link",
        "unlink", "symlink", "readlink", "chmod", "fchmod", "chown", "fchown",
        "lchown", "umask", "gettimeofday", "getrlimit", "getrusage", "sysinfo",
        "times", "ptrace", "getuid", "syslog", "getgid", "setuid", "setgid",
        "geteuid", "getegid", "setpgid", "getppid", "getpgrp", "setsid", "setreuid",
        "setregid", "getgroups", "setgroups", "setresuid", "getresuid", "setresgid",
        "getresgid", "getpgid", "setfsuid", "setfsgid", "getsid", "capget", "capset",
        "rt_sigpending", "rt_sigtimedwait", "rt_sigqueueinfo","rt_sigsuspend",
        "sigaltstack", "utime", "mknod", "uselib", "personality", "ustat", "statfs",
        "fstatfs", "sysfs", "getpriority", "setpriority", "sched_setparam",
        "sched_getparam", "sched_setscheduler", "sched_getscheduler",
        "sched_get_priority_max", "sched_get_priority_min",
        "sched_rr_get_interval", "mlock", "munlock", "mlockall", "munlockall",
        "vhangup", "modify_ldt", "pivot_root","_sysctl","prctl", "arch_prctl",
        "adjtimex", "setrlimit", "chroot", "sync", "acct", "settimeofday", "mount",
        "umount2", "swapon", "swapoff", "reboot", "sethostname", "setdomainname",
        "iopl", "ioperm", "create_module", "init_module", "delete_module",
        "get_kernel_syms", "query_module", "quotactl", "nfsservctl", "getpmsg",
        "putpmsg", "afs_syscall", "tuxcall", "security", "gettid", "readahead",
        "setxattr", "lsetxattr", "fsetxattr", "getxattr", "lgetxattr", "fgetxattr",
        "listxattr", "llistxattr", "flistxattr", "removexattr", "lremovexattr",
        "fremovexattr", "tkill", "time", "futex", "sched_setaffinity",
        "sched_getaffinity", "set_thread_area", "io_setup", "io_destroy",
        "io_getevents", "io_submit", "io_cancel", "get_thread_area",
        "lookup_dcookie", "epoll_create", "epoll_ctl_old", "epoll_wait_old",
        "remap_file_pages", "getdents64", "set_tid_address", "restart_syscall",
        "semtimedop", "fadvise64", "timer_create", "timer_settime", "timer_gettime",
        "timer_getoverrun", "timer_delete", "clock_settime", "clock_gettime",
        "clock_getres", "clock_nanosleep", "exit_group", "epoll_wait", "epoll_ctl",
        "tgkill", "utimes", "vserver", "mbind", "set_mempolicy", "get_mempolicy",
        "mq_open", "mq_unlink", "mq_timedsend", "mq_timedreceive","mq_notify",
        "mq_getsetattr", "kexec_load", "waitid", "add_key", "request_key", "keyctl",
        "ioprio_set", "ioprio_get", "inotify_init", "inotify_add_watch",
        "inotify_rm_watch", "migrate_pages", "openat", "mkdirat", "mknodat",
        "fchownat", "futimesat", "newfstatat", "unlinkat", "renameat", "linkat",
        "symlinkat", "readlinkat", "fchmodat", "faccessat", "pselect6", "ppoll",
        "unshare", "set_robust_list", "get_robust_list", "splice", "tee",
        "sync_file_range", "vmsplice", "move_pages", "utimensat", "epoll_pwait",
        "signalfd", "timerfd_create", "eventfd", "fallocate", "timerfd_settime",
        "timerfd_gettime", "accept4", "signalfd4", "eventfd2", "epoll_create1",
        "dup3", "pipe2", "inotify_init1", "preadv", "pwritev", "rt_tgsigqueueinfo",
        "perf_event_open", "recvmmsg", "fanotify_init", "fanotify_mark", "prlimit64"
    };
    static const size_t kNumNames = sizeof(names)/sizeof(names[0]);
    if (num >= 0 && (size_t)num < kNumNames) return names[num];
    return "unknown";
}

/**
 * Function: straceChild
 * Called in the child before execvp. Arranges for the kernel to stop
 * this process at every syscall boundary and report each stop to the
 * parent via waitpid.
 *
 * TODO: one ptrace call is all you need.
 */
void straceChild() {
    // TODO
}

/**
 * Function: straceParent
 *
 * Drives the ptrace event loop. Each iteration:
 * 1. Resume the child with PTRACE_SYSCALL (stops at next boundary).
 * 2. waitpid to detect the stop (or exit).
 * 3. Fetch registers with PTRACE_GETREGS into a struct user_regs_struct.
 * 4. Toggle between entry and exit stops:
 * entry: record orig_rax as the current syscall number.
 * exit: print "syscall_name(...) = rax\\n".
 *
 * The first waitpid (before the loop) absorbs the initial SIGSTOP that
 * PTRACE_TRACEME causes when the child first calls execvp.
 */
void straceParent(pid_t child) {
    int status;
    waitpid(child, &status, 0); // absorb initial SIGSTOP from PTRACE_TRACEME
    bool atEntry = true;
    long currentSyscall = -1;
    while (true) {
        // TODO: ptrace(PTRACE_SYSCALL, child, NULL, NULL)
        // TODO: waitpid(child, &status, 0); if (WIFEXITED(status)) break;
        struct user_regs_struct regs;
        // TODO: ptrace(PTRACE_GETREGS, child, NULL, &regs)
        if (atEntry) {
            // TODO: record regs.orig_rax in currentSyscall
        } else {
            // TODO: cerr << syscallName(currentSyscall) << "(...) = " << regs.rax << "\\n";
        }
        atEntry = !atEntry;
        (void)regs; (void)currentSyscall; // remove once implemented
        break; // remove once implemented
    }
}
Wiring into lash.cc#include "lash-strace.h"Add "strace" to kSupportedBuiltins. In handleBuiltin, when the command is strace:Validate that exactly one command follows (throw LASHException if not).fork(). Child: straceChild() then execvp. Parent: straceParent(pid).Extension 5: Scripting ModeWhen invoked as lash script.sh, read commands from the file instead of the terminal, supporting:# comments and blank lines (skipped)VAR=value assignments and $VAR expansion (from Extension 2)if <condition> / then / else / fiwhile <condition> / do / doneThe condition of an if or while is itself a command: exit status 0 means true, nonzero means false exactly as in POSIX shells. Add both files below and add lash-script.cc to LIB_SRC.lash-script.hC++/**
 * File: lash-script.h
 *
 * Declares the scripting engine. The line reader and classifier are
 * fully provided. You implement executeIf, executeWhile, and
 * executeScript (the recursive dispatcher).
 * executeCommand is defined in lash.cc (where it can call the static
 * handleBuiltin and createJob); declare it extern here so lash-script.cc
 * can call it.
 */
#pragma once
#include <iostream>
#include <string>

enum class ScriptLineType {
    Command, If, Then, Else, Fi, While, Do, Done, Comment, EndOfFile
};

struct ScriptLine {
    ScriptLineType type;
    std::string text; // command text for Command / If / While; empty otherwise
};

// Provided: reads and classifies the next meaningful line from in.
ScriptLine readScriptLine(std::istream& in);

// Defined in lash.cc: parses text as a pipeline and runs it.
// Returns 0 on success, nonzero on failure (used as condition truth value).
int executeCommand(const std::string& text);

// Implemented by you in lash-script.cc.
int executeScript(std::istream& in);
lash-script.cc (skeleton - readScriptLine fully provided)C++/**
 * File: lash-script.cc
 *
 * Implements the scripting engine for lash.
 * Fill in the three TODO functions.
 */
#include "lash-script.h"
#include "lash-exception.h"
#include <sstream>
#include <vector>
#include <algorithm>
#include <cctype>

using namespace std;

//
// Provided: readScriptLine do not modify.
//
static string trimStr(const string& s) {
    size_t b = s.find_first_not_of(" \\t\\r\\n");
    if (b == string::npos) return "";
    return s.substr(b, s.find_last_not_of(" \\t\\r\\n") - b + 1);
}

ScriptLine readScriptLine(istream& in) {
    string raw;
    while (getline(in, raw)) {
        string line = trimStr(raw);
        if (line.empty() || line[0] == '#') continue;
        struct { const char *kw; ScriptLineType t; } sole[] = {
            {"then", ScriptLineType::Then},
            {"fi", ScriptLineType::Fi},
            {"done", ScriptLineType::Done},
            {"else", ScriptLineType::Else},
            {"do", ScriptLineType::Do}
        };
        for (auto& e : sole)
            if (line == e.kw) return {e.t, ""};
        if (line.substr(0, 3) == "if " || line == "if")
            return {ScriptLineType::If, line.size() > 3 ? trimStr(line.substr(3)) : ""};
        if (line.substr(0, 6) == "while " || line == "while")
            return {ScriptLineType::While, line.size() > 6 ? trimStr(line.substr(6)) : ""};
        return {ScriptLineType::Command, line};
    }
    return {ScriptLineType::EndOfFile, ""};
}

//
// TODO: implement the three functions below.
//

/**
 * Function: executeIf
 *
 * Called immediately after an If line has been consumed. conditionText
 * holds the condition command (already stripped of the leading "if ").
 *
 * Algorithm:
 * 1. Execute conditionText; remember whether it returned 0 (true).
 * 2. Read lines until Then (throw LASHException if not found first).
 * 3. Read and buffer the then-body until Else or Fi.
 * 4. Read and buffer the else-body (if Else was found) until Fi.
 * 5. Execute the appropriate body by running each buffered command
 * through executeCommand.
 *
 * Hint: buffer bodies as vector<string> and re-run them sequentially.
 * Nested if/while inside a body is a bonus challenge.
 */
static int executeIf(istream& in, const string& conditionText) {
    // TODO
    return 0;
}

/**
 * Function: executeWhile
 *
 * Called immediately after a While line has been consumed. conditionText
 * holds the loop condition command.
 *
 * Algorithm:
 * 1. Read and buffer all lines between Do and Done into a vector<string>.
 * Throw LASHException if Do or Done is missing.
 * 2. Loop: evaluate conditionText; if nonzero, break.
 * Otherwise, execute each buffered line via executeCommand.
 *
 * Hint: re-execute the body by building a string stream from the buffered
 * lines and passing it to executeScript, or by calling executeCommand
 * directly on each line.
 */
static int executeWhile(istream& in, const string& conditionText) {
    // TODO
    return 0;
}

/**
 * Function: executeScript
 *
 * Main dispatch loop. Reads lines from in and dispatches to executeCommand,
 * executeIf, or executeWhile. Returns the exit status of the last command,
 * or 0 if no commands ran. Throws LASHException on structural errors.
 */
int executeScript(istream& in) {
    int lastStatus = 0;
    while (true) {
        ScriptLine sl = readScriptLine(in);
        switch (sl.type) {
            case ScriptLineType::EndOfFile: return lastStatus;
            case ScriptLineType::Comment:
            case ScriptLineType::Command:
                lastStatus = executeCommand(sl.text); break;
            case ScriptLineType::If:
                lastStatus = executeIf(in, sl.text); break;
            case ScriptLineType::While:
                lastStatus = executeWhile(in, sl.text); break;
            default: throw LASHException("Unexpected keyword outside control structure.");
        }
    }
}
Wiring into lash.ccAdd #include "lash-script.h" and #include <fstream>. Then add executeCommand (it belongs here because handleBuiltin and createJob are static):C++/**
 * Function: executeCommand
 *
 * Parses text as a pipeline and runs it exactly as the REPL would.
 * Returns 0 on success, 1 on error. Used by the scripting engine.
 */
int executeCommand(const string& text) {
    if (text.empty()) return 0;
    try {
        pipeline p(text);
        if (!handleBuiltin(p)) createJob(p);
    } catch (const LASHException& e) {
        cerr << e.what() << endl;
        return 1;
    }
    return 0;
}
At the top of main, before rlinit, detect scripting mode:C++if (argc >= 2 && argv[1][0] != '-') {
    ifstream script(argv[1]);
    if (!script) {
        cerr << "lash: cannot open " << argv[1] << ": " << strerror(errno) << endl;
        return 1;
    }
    installSignalHandlers();
    return executeScript(script);
}
What you need to implement: executeIf, executeWhile, and (optionally) threading the real exit status out of your SIGCHLD handler into executeCommand's return value."""with open("lash_Landshut_SHell.md", "w", encoding="utf-8") as f:f.write(markdown_content)print("[file-tag: lash_Landshut_SHell.md]")