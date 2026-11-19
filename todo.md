# To Do List

## AI Integration and Features
1. Multiple agent chats
2. Fix new chat context issue when tabs change
3. Create agent pooling controls
4. Allow for chat logic tracing in debug logs
5. Have each AI agent create a new local branch whenever work is being done
6. Enhance AI dialog windows

## UI
1. Correct explorer background color
2. Refactor explorer refresh/update since it's laggy when files change
3. Allow keyboard shortcuts in the explorer for copy/cut/paste/delete
4. Allow for multiple carets with middle-button push
5. Fix custom icon selection dialog
6. Clean up process tab window to be more organized and visually distinct
7. Allow for context menu items to be contolled from .crlf defitions
    - Scrip exceution
8. Integrate smart file searching dialog
9. Make debug / linter output more user friendly
10. Create explorer item text color selections for different states:
    - Folders with open files
    - Open files
    - Recently changed files
11. Allow terminal windows to be rendered in full tabs

## Autocomplete
1. Allow for type and enum autocompletion.
2. Create integration for AI code completion logic and abilities.

## Security
1. Only allow execution of pinned and hashed scripts in the .crlf/scripts folder for auto-running scripts
2. Show pinned scripts metadata and hashes in debug log / trace

## Terminal
1. Allow for copy and paste actions
2. Integrate AI chat window into the terminal for "smart" work
3. Add circuit breakers to allow for human-in-the-loop supervision when commands are being executed