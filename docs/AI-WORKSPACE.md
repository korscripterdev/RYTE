# AI workspace

Open **AI → Open Agent Workspace** (Korean: **AI → 작업실 열기**), the workspace button in AI Chat, or **AI Workspace** on Workspace Home. Open the project folder first to run tasks. Account setup is available without a project.

## Assign and run work

The initial team contains Implementation, Review and Tests agents. Add or remove agents, change their order, and edit each agent's name, role, provider, model and assignment. Enter the shared objective at the top.

**Start Team** works in the open project folder in four steps, one agent at a time. You give the request once; after that the agents talk to each other: each agent receives the latest teammate message as the message it answers. 1) **Planning:** every agent says, from its role, what needs doing, who should do it and in what order; nobody works yet. 2) **Assignments and order:** the first agent in the list gives each teammate a concrete assignment and ends with a line `ORDER: name, name, ...`. 3) **Work:** only now do agents work, in that order (teammates left out of the line do not run; if the line is missing or names nobody, list order is used). 4) **Final result:** the first agent summarizes what each did against the plan in one answer. Planning, assignment and the final step are told not to change files; work steps may edit when that agent allows edits (this is an instruction to the model, enforced only by the CLI's own permission mode). A team of one agent runs once. Failures stop the remaining queue. The number of steps is bounded; the application does not create an unbounded conversation loop or claim a completed process proves that tests passed.

Use **Run This Agent** for one assignment. **Agent Conversation** accepts follow-ups for the selected agent. **Team Conversation** shows the discussion as a chat: round dividers, each message headed `Agent → who it answers`, and a line naming the teammates whose messages that agent was given. The round instructions sent to the CLIs stay in each agent's own Agent Conversation. **Send to Team** runs the same discussion for a new request. **Forward Result** sends an agent's last completed response to another agent. Failed partial responses are retained in history but are not forwarded as completed team results.

The default access mode is **Analyze and plan**. **Allow file edits** selects the official CLI's edit-enabled mode. RYTE never supplies a permission/sandbox bypass flag. Additional CLI permissions may still require an interactive session; the existing AI CLI terminal commands remain available for those workflows. These modes rely on each CLI's permission implementation, not an additional RYTE operating-system sandbox.

## Connect an account

Select a provider and use **Connect Account**. The connection window embeds RYTE's terminal and runs the original, unmodified CLI:

- Claude Code: `claude auth login`; status uses `claude auth status`.
- Gemini CLI: `gemini`; use its official Google sign-in chooser. Gemini is marked verified only after a successful request because this integration does not invent a credential-status endpoint.
- Codex: `codex login`; status uses `codex login status`.

A browser may open as part of the official login. RYTE does not read browser cookies, import OAuth tokens, or collect passwords. Missing CLIs can be installed only after the user selects **Install Official CLI** in the connection window. Existing CLI API-key/environment configuration still applies and may have different billing from a subscription.

Agents for a provider share that CLI's current local account. This version does not maintain isolated identities for multiple accounts of the same provider. Use the official CLI account flow to switch accounts. A saved agent configuration is not an authentication credential, and an installed executable alone is not proof of successful sign-in.

Choose the CLI default model or type a model ID supported by the account. Claude also offers its documented model aliases. Model availability is validated by the provider when a request runs; the app does not present guessed account entitlements.

Official references: [Claude CLI](https://code.claude.com/docs/en/cli-reference), [Claude integration and authentication conditions](https://code.claude.com/docs/en/legal-and-compliance), [Gemini authentication](https://geminicli.com/docs/get-started/authentication/), [Gemini command options](https://geminicli.com/docs/cli/cli-reference/), [Codex commands](https://developers.openai.com/codex/cli/reference/).

## Storage and execution

Configuration and recent conversation are saved atomically under RYTE's application-data `agent-workspaces` folder, keyed by the project path. Authentication credentials remain owned by the official CLI. Unknown/newer or malformed workspace files are preserved rather than overwritten. The app retains up to 200 messages and limits individual messages and request context.

CLI prompts are sent through standard input, not interpolated into shell commands or exposed as command-line prompt arguments. Structured output is streamed into the conversation. A ten-minute runtime limit ends stalled requests. **Stop** cancels pending jobs and terminates the active process tree on supported platforms. Closing a running workspace also stops its active runner. Turning off AI in settings prevents new runs and stops the current queue.

The parser, request arguments, state serialization, bounded handoff context, subprocess input, failures, cancellation and timeout have local fixture tests in `tst_agentworkspace`. Provider login and paid model access require the user's real account and are not exercised by those fixtures.

For native fixture runs, combine the existing `RYTE_TEST_SCRIPT` driver with `RYTE_TEST_DATA_DIR` pointing to a disposable directory. The override is ignored outside test-driver runs and keeps fixture state out of real application data.

## Reviewing changes

Before agents that may edit files run, the workspace saves a project snapshot (the Recovery Center's content-addressed store, named "Before AI agents"). When the queue ends, the **Changes** tab compares the folder with it and lists added, modified and deleted files; the list includes any edit made in the folder meanwhile, not only the agents'. **Review** opens the diff editor with the live file on the right, where **Revert This Change** puts one hunk back (undoable, saved like any edit). **Revert File** / **Revert All** restore through `Snapshots::restore`, which first saves the current state; files the agents created are moved to the trash, never deleted. **Keep All** forgets the snapshot; the next editing run takes a new one. The snapshot id is saved with the workspace. It is an automatic snapshot, so Recovery Center pruning can remove it; the tab then says the changes can no longer be listed.
