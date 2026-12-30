# Processing: what is running, and who is doing what

The owner approved this design on 2026-12-30, in the chat, from a sketch.

## Why

Processing was htop in a terminal: a list of processes for people who know
what a process is. The owner wants what Activity Monitor and Task Manager do:
see what runs, who runs it and what it takes, and stop an app that hangs.

## What the person sees

- **Four tiles** with the last two minutes as a line: Processor, Memory,
  Network (the whole computer) and Temperature. A pointer on a line shows the
  value there. A computer without a sensor has three.
- **Apps | Everything**, and Search. Apps has one line for each app, however
  many processes it has. Everything adds what works in the background, with
  plain names ("Wi-Fi", "Sound"), and the kernel as one line.
- **Name, Who, Processor, Memory**: the busiest first; a click on a heading
  sorts by it, a second click turns it round. Who is You, System, or another
  person's name.
- **A click on a line** opens its details: how long it has run, what it is, its
  processes, and for the person's own apps Quit and Force Quit.
- **Quit** closes the app's windows, as their close buttons do, so that it can
  ask to save. An app without a window that can be found is told to end; as it
  may lose work, Processing asks first. **Force Quit** always asks first.
- The desktop, the services and what others run are shown, and cannot be quit.
- **Ctrl+Shift+Esc** opens it.

## Approaches

| | For | Against |
|---|---|---|
| **An app of our own that reads /proc** (chosen) | One line for each app; looks and works like the rest | Ours to look after |
| GNOME System Monitor | Ready | Lists processes, not apps; looks different; nine more packages |
| htop with another look | Little work | Still a terminal with processes |

## How it works

- **What runs** comes from `/proc`, on a thread of its own, every two seconds,
  and only while the window can be seen: not when it is minimised or closed.
- **One app** is one systemd unit, or several with the same app in their name:
  the shell, `mfruitos-core` and others start each app in a unit named for it
  (`app-<launcher>-<ID>…`), and every process it starts stays in there. So the
  control group in `/proc/<pid>/cgroup` says which app a process belongs to, and
  whose it is.
- **Names and icons** of apps come from `mfruitos-core`, and those of services
  from a table of the ones mFruit OS has; for any other, from systemd's
  description of it. A service with the same name as an app that is installed,
  such as RustDesk's, is among the apps.
- **Processor** is the share of the whole computer, so that the lines add up to
  the tile. It is smoothed a little, and the lines stay where they are while
  the pointer moves over them: a line that jumps away cannot be clicked.
  (0.3: a line moves only on a clear change, of a whole percent. On the Pi,
  idle apps between 0% and 1% had changed places 11 times in 48 seconds.)
- **Memory** of the person's own processes is their fair share (PSS): memory
  that several share counts once. The kernel does not give it for others'
  processes; theirs is what they have less what can be shared, an estimate.
- **Quit** asks labwc to close the windows (`wlr-foreign-toplevel-management`,
  as the shell does). **Force Quit** asks the person's own systemd to end the
  unit (`KillUnit`), which ends every process of the app. Nothing here runs as
  root or asks for a password, and Processing sends no signals itself: it can
  end only units of the person's own that are apps.

## Costs

On the Raspberry Pi 4 there are about 190 processes. A look at all of them
took 28 ms in a trial in Python, and the fair memory of the person's own
another 36 ms, which is why that is read only every third time.

## Left out

- Network use of each app: the kernel does not say it without root.
- The use of disks, and each processor core by itself.
- Changing priorities, and ending single processes.
