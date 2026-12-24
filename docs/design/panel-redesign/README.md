# The panel redesign (N-901r): research and proposal

2026-12-24. Status: **Bert chose A, Tidy (2026-12-24); BUILT the same day** (nisse-panel 0.1-69, nisse-shell 0.1-14), pictures from a live session in
`built-pages.png` and `built-settings.png`; what A does and leaves out is at the end. Drawings: `options.png` (three ways), `one-column.png` (every page of the recommended one), both made from `mock.html`. `today.png` is
the panel as it is, taken from a live session with `tools/vm/panel_shots.py`.

## What is wrong today

Seen in the pictures, read in the code, or said by Bert after the first real install (N-901n).

1. **A quarter of the panel is used before the conversation starts**: status, Stop All AI, tabs, "After a reboot", Backend. Five rows, on every chat, for things touched once a month.
2. **An answer is hard to give.** The chat says "The AI needs your OK" and Review opens another page. There the request is one line of text; Approve and Deny appear only after that
   line is pressed, and nothing says so. Bert: he did not understand how to approve, and was never told he needed to.
3. **The words are the program's own**: Backend: max, Authority: autonomous, "nothing (fail)", `sessions-at-boot {"dropped":0,...}` in the log.
4. **Settings is one page with eighteen sections.** It opens with an orange warning that no settings file exists (which is normal) and a file path. Save sits in the middle and
   belongs to the part above it only. Undoing a change to the system, the thing looked for in a hurry, is near the bottom.
5. **The log's five filters take a third of its page** and are used by few.
6. **A new chat is an empty rectangle.** Nothing says what nisse can do.
7. **Stop All AI is meant to be red and is not**: the desktop's button style ignores the color the panel asks for.
8. The box to write in is one line high and has no Send button; two tabs fill the width.
9. On the AI Native desktop the third column's heading sits 10 px higher than the other two.

## What others found

A finding is from people who were watched or asked; a rule is a design guide's; the rest is an author's opinion.

| Source | What it says | Kind |
|---|---|---|
| [Let the Agent Do It?](https://arxiv.org/abs/2610.06047) (18 interviews, 115 answers; people who work with software, so not our users; only the abstract was read) | People decide by how risky the action is and whether it fits what they asked. Under time pressure they look less. What happens behind the scenes stays unclear to them | finding |
| The same | Make plain whether an action can be taken back. Do not read repeated yeses as a wish. Refusing one action is not refusing the whole task | opinion |
| [NN/g, AI chatbots](https://nngroup.com/articles/ai-chatbots-design-guidelines) | People use only what they know is there: say what it can do. Do not scroll to the end of a long answer: stay at its top | finding and opinion |
| [NN/g, prompt suggestions](https://www.nngroup.com/articles/designing-use-case-prompt-suggestions/) | Things to press, near the box, easy to ignore | opinion |
| [KDE, layout](https://develop.kde.org/hig/layout_and_nav/) and [simple by default](https://develop.kde.org/hig/simple_by_default/) | Five places or fewer: a tab bar, and in a narrow window it goes below. No status bar in a narrow window. Important actions stay visible. Undo for what is hard to redo | rule |
| [Android settings](https://source.android.com/docs/core/settings/settings-guidelines?hl=en) | More than 10 to 15 items overwhelm. Each row shows its present value. Search | rule |
| [Smashing Magazine, agents](https://smashingmagazine.com/2026/02/designing-agentic-ai-practical-ux-patterns/) | Say the plan before acting, keep a list of what was done, with Undo beside each | opinion |

Not found: any study of how ordinary computer owners judge the risk of an AI's request, or of Undo against asking first.

One thing here goes against a source: today the chat follows the newest line because Bert asked for it (N-901p 3j). It stays so, except that a finished answer longer than the panel
leaves its first line in view.

## Three ways

- **A. Tidy.** The four pages stay. The top rows fold into one, the answer moves into the chat, the words become plain, Settings is grouped. About a third of the work of B.
- **B. One Column (recommended).** Three places: Chat, Activity, Settings. What belongs to the conversation sits in it: its name opens the list of chats, the answer card is a
  message, the AI and its freedom are beside the box. Approvals, the audit log and system undo become one Activity page. Settings is seven rows that each say what is chosen.
- **C. Just Talk.** Only the conversation; everything else is behind Menu or asked for in words. The calmest to look at. But it hides Settings and the log, which KDE's guide warns
  against, and it depends on an AI that answers: offline with the small model, or before an AI is set up, there would be little to hold on to.

B, because it fixes all nine points and C fixes them by hiding them. A leaves the log and the answers on pages of their own.

## What B does, in detail

- **The answer card.** What will happen as a question, then what it touches and whether it can be taken back, then Allow and Don't Allow. The command is under Details. The daemon
  must supply the "taken back" part by the kind of action; where it does not know, the card says "nisse cannot undo this." and does not guess. A request from another chat shows as a
  strip at the top of whichever page is open. There is no "always allow".
- **Stop AI** is in the same corner of every page, outlined in Ember. After it is pressed the header is the paused banner of today.
- **Chats.** Pressing the name lists them all with what each is doing. Tabs, Library and "After a reboot" become this one list; a chat stays until it is deleted.
- **Beside the box**: which AI, and how free it is (Acts by Itself, Asks First). Usage of the account is shown when it passes 80 percent, and always in Settings.
- **Activity**: one line of plain words for each thing done, with who said yes, and Undo where a snapshot exists. Undoing puts the system back to before that change, so when later
  changes go with it the question says which. The program's own events are behind Filter, and Export stays there.
- **Settings**: Your AI, What It May Do, Devices and Sync, Passwords and Keys, This Computer, Automatic Jobs, Move or Rebuild. Changes apply at once, as KDE's guide asks; Save
  disappears. Addresses, model names and the settings file's path are one level down, under Your AI.
- **The desktop**: the three columns' headings on one line. When the panel is the third column its header is the same as elsewhere.
- **The look** stays Ember and Nunito. Ember marks only what waits for the person, Send and Stop.

What does not change: the daemon's protocol for approvals, the audit log's file, the sidebar's edge and shortcut, the keyboard's Escape.

## How it would be built

Five steps, each with its own tests, all before the next ISO: the header and the chat list; the answer card and its "taken back" words from the daemon; the box and the new chat;
Activity; Settings. Then the picture script again beside `one-column.png`.

(The two sections above are B's, which was not chosen. They stay as the record of what a later step could take from.)

## What was built (A)

- **One row at the top of every page**: "Claude acts by itself, 34% of 5 hours used" and Stop All AI, which now is drawn by the panel and stands out. The usage is the fuller of the two
  windows; all of it is in the tooltip and under Settings, Your AI.
- **Chat Options** (the three dots at the end of the tabs): the chat's AI, what a restart does to it, its name. They took two rows above every conversation.
- **The answer card**, in the chat the request belongs to and on the Approvals page: what the AI wants by the guard's category, the command or file, why, whether it can be taken back
  where that is known, Allow, Don't Allow, Details. Requests of another chat are said in one line with Show. One request at a time; after an answer the next one takes no press for
  0.6 seconds, so a double click cannot allow two things. A program's own words ("Move 14 installers to the trash") are the question where there are any.
- **Settings** opens on eight groups that each say what is chosen; Save is in reach wherever something was changed. A computer without a settings file no longer opens on a warning.
  Kill Switch and Usage left the page: both are at the top of every page.
- **The audit log** says what a record is in plain words and never prints raw JSON in the list (press a record for all of it); its filters are behind Filter, which counts the set ones.
- **Plain words** in one place, `panel/qml/Words.js`: AI for backend, asks first for supervised, and so on. The daemon's names and the settings file keep theirs.
- The desktop's three column headings stand on one line.

Left out, being B's: one Activity page with Undo beside each thing, the list of chats in place of the tabs, suggestions in an empty chat, Send and a taller box, changes that apply
without Save, Search in Settings. Faults 6 and 8 of the list at the top therefore stand.
