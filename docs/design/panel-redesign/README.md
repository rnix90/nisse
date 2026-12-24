# The panel redesign (N-901r): research and proposal

2026-12-24. Status: PROPOSED, Bert chooses. Drawings: `options.png` (three ways), `one-column.png` (every page of the recommended one), both made from `mock.html`. `today.png` is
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
