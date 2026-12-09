---
name: tss-qemu-commit-messages
description: Drafts git commit messages using Conventional Commits v1.0.0, subject/body length rules, and project types. Use when writing commit messages, analyzing staged changes for a commit, or when the user mentions commits, conventional commits, or message format for this repository.
disable-model-invocation: false
---

# Commit messages (Nokia Target SoC Simulator QEMU)

## Workflow

1. Inspect the change set (`git diff`, `git status`, and staged vs unstaged as needed).
2. Pick the **type** from the allowed list below (required). Add an optional **scope** (noun, codebase area) only if it clarifies the change.
3. Write the **subject**: imperative mood, lowercase type, description starts with lowercase, no trailing period, **50–72 characters (aim ~50)**.
4. If a body is warranted: wrap at **72 characters**; explain **what and why**, not how; separate subject from body with one blank line.
5. Add footers only when needed (e.g. `BREAKING CHANGE:`, issue references).

## Subject line self-check

The subject should complete: *If applied, this commit will **\<your subject line\>*** (after the colon, the description part reads naturally).

## Template

```
<type>[optional scope]: <description>

[optional body]

[optional footer(s)]
```

---

## Git Commit Message Guidelines - Conventional Commits

**This project follows [Conventional Commits v1.0.0](https://www.conventionalcommits.org/en/v1.0.0/)**

### Rules

1. **Type must be lowercase:** `feat` not `Feat`
2. **Description must start with lowercase letter:** `add feature` not `Add feature`
3. **Limit the subject line to 50-72 characters (preferably closer to 50)**
4. **Do not end the subject line with a period**
5. **Use the imperative mood** ("Add feature" not "Added feature")
6. **Wrap the body at 72 characters**
7. **Explain what and why, not how**

### Subject Line Format

Use imperative mood - the subject should complete this sentence:
> "If applied, this commit will **[your subject line]**"

### Types (Required)
- **feat**: New feature for the user
- **fix**: Bug fix for the user  
- **docs**: Documentation changes
- **style**: Formatting, missing semicolons, etc (no code change)
- **refactor**: Code change that neither fixes bug nor adds feature
- **perf**: Performance improvement
- **test**: Adding/updating tests
- **build**: Build system or dependency changes
- **ci**: CI/CD configuration changes
- **chore**: Maintenance tasks (no production code change)
- **revert**: Reverts previous commit

### Scope (Optional)
- Scope is a noun describing a section of the codebase

### Commit Message Template
```
<type>[optional scope]: <description>

[optional body]

[optional footer(s)]
```

---

## Examples (shape only; adjust length to rules)

**Subject-only:**
```
fix(qemu): correct tpm state transition on reset
```

**With body (72-char wrap in real output):**
```
feat(build): add optional rust tpm backend

Users need the backend for local integration tests without
full hardware. Keeps default build unchanged.
```

Do not invent scopes; omit scope if no clear noun fits the change.
