# Contributing to Operation AQI

## Branch policy

The project uses only the `main` branch. Do not create additional
branches for routine project work.

## Before editing

Run:

    git switch main
    git pull --ff-only origin main
    git status

Confirm that your working tree is clean before beginning work.

## After editing

Review your changes:

    git diff
    git status

Stage only the files related to your task:

    git add path/to/your/file

Commit with a descriptive message:

    git commit -m "Describe the change"

Push to the shared branch:

    git push origin main

## Team coordination

- Coordinate before editing the same file.
- Pull the latest changes before beginning work.
- Commit small, focused changes.
- Do not force-push to main.
- Do not commit passwords, tokens, private keys or local environment files.
- If a push is rejected because another teammate pushed first, inspect
  the repository state, pull with fast-forward only, resolve any
  conflicts carefully, and then push again.
