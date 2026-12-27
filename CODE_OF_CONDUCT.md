# Contributor Covenant Code of Conduct

## Our Pledge

We as members, contributors, and leaders pledge to make participation in our
community a harassment-free experience for everyone, regardless of age, body
size, visible or invisible disability, ethnicity, sex characteristics, gender
identity and expression, level of experience, education, socio-economic status,
nationality, personal appearance, race, caste, color, religion, or sexual
identity and orientation.

We pledge to act and interact in ways that contribute to an open, welcoming,
diverse, inclusive, and healthy community.

## Our Standards

Examples of behavior that contributes to a positive environment for our
community include:

- Demonstrating empathy and kindness toward other people
- Being respectful of differing opinions, viewpoints, and experiences
- Giving and gracefully accepting constructive feedback
- Accepting responsibility and apologizing to those affected by our mistakes,
  and learning from the experience
- Focusing on what is best not just for us as individuals, but for the overall
  community

Examples of unacceptable behavior include:

- The use of sexualized language or imagery, and sexual attention or advances
  of any kind
- Trolling, insulting or derogatory comments, and personal or political
  attacks
- Public or private harassment
- Publishing others' private information, such as a physical or email
  address, without their explicit permission
- Other conduct which could reasonably be considered inappropriate in a
  professional setting

## Enforcement Responsibilities

Community leaders are responsible for clarifying and enforcing our standards
of acceptable behavior and will take appropriate and fair corrective action in
response to any behavior that they deem inappropriate, threatening, offensive,
or harmful.

Community leaders have the right and responsibility to remove, edit, or reject
comments, commits, code, wiki edits, issues, and other contributions that are
not aligned to this Code of Conduct, and will communicate reasons for
moderation decisions when appropriate.

## Scope

This Code of Conduct applies within all community spaces, and also applies
when an individual is officially representing the community in public spaces.
Examples of representing our community include using an official email
address, posting via an official social media account, or acting as an
appointed representative at an online or offline event.

For this project, "community spaces" includes:

- The GitHub repository: issues, pull requests, discussions, commit comments,
  and code review comments
- Any chat or forum used by the project (if one is established)
- Any in-person meeting, conference, or hackathon where the project is
  represented

"Representing the community" includes:

- Posting from a project-owned account
- Speaking on behalf of the project at a conference or meetup
- Acting as a maintainer or reviewer in an official capacity

## Enforcement

Instances of abusive, harassing, or otherwise unacceptable behavior may be
reported to the community leaders responsible for enforcement at:

**[conduct@example.com]**

Replace the address above with the actual contact address before publishing
this repository. If you do not want to publish an email address, replace this
section with instructions to use the repository's private vulnerability
reporting or a GitHub contact form.

All complaints will be reviewed and investigated promptly and fairly.

All community leaders are obligated to respect the privacy and security of the
reporter of any incident.

### What to include in a report

A useful report includes:

- **What happened** — a description of the behavior, with dates and locations
  (issue URL, comment URL, etc.) if applicable
- **Who was involved** — usernames or other identifiers
- **Any supporting evidence** — screenshots, links, quotes
- **What you have already tried** — if you have attempted to resolve the
  issue directly with the other party
- **What outcome you are seeking** — an apology, a warning, removal from the
  project, etc.

You do not need to include all of these. A report with just "this happened,
here is the link" is still actionable.

### What happens after a report

1. **Acknowledgment** — a maintainer acknowledges receipt within **3 business
   days**. If you do not receive an acknowledgment, please follow up — the
   report may have been missed.
2. **Investigation** — a maintainer reviews the report and any available
   evidence. They may contact you for clarification and may contact the other
   party to hear their side.
3. **Decision** — a maintainer decides on an outcome (see [Enforcement
   Guidelines](#enforcement-guidelines) below) and communicates it to both
   parties.
4. **Appeal** — if you disagree with the outcome, you may appeal by replying
   to the same contact address. Appeals are reviewed by a different maintainer
   if possible.

Reports are confidential. The maintainers will not disclose the identity of
the reporter to the other party without the reporter's explicit permission.

## Enforcement Guidelines

Community leaders will follow these Community Impact Guidelines in determining
the consequences for any action they deem in violation of this Code of
Conduct:

### 1. Correction

**Community Impact**: Use of inappropriate language or other behavior deemed
unprofessional or unwelcome in the community.

**Consequence**: A private, written warning from community leaders, providing
clarity around the nature of the violation and an explanation of why the
behavior was inappropriate. A public apology may be requested.

### 2. Warning

**Community Impact**: A violation through a single incident or series of
actions.

**Consequence**: A warning with consequences for continued behavior. No
interaction with the people involved, including unsolicited interaction with
those enforcing the Code of Conduct, for a specified period of time. This
includes avoiding interactions in community spaces as well as external
channels like social media. Violating these terms may lead to a temporary or
permanent ban.

### 3. Temporary Ban

**Community Impact**: A serious violation of community standards, including
sustained inappropriate behavior.

**Consequence**: A temporary ban from any sort of interaction or public
communication with the community for a specified period of time. No public or
private interaction with the people involved, including unsolicited
interaction with those enforcing the Code of Conduct, is allowed during this
period. Violating these terms may lead to a permanent ban.

### 4. Permanent Ban

**Community Impact**: Demonstrating a pattern of violation of community
standards, including sustained inappropriate behavior, harassment of an
individual, or aggression toward or disparagement of classes of individuals.

**Consequence**: A permanent ban from any sort of public interaction within
the community.

## Project-Specific Notes

The following notes apply to this project specifically. They do not modify
the Contributor Covenant; they clarify how it applies to a small firmware
project.

### Safety-critical code reviews

This project is a radio transmitter firmware. Some code paths are
safety-critical — see [CONTRIBUTING.md](CONTRIBUTING.md#safety-critical-code)
for the list. The Code of Conduct applies to code reviews of safety-critical
changes:

- **Be specific about concerns.** "This is wrong" is not helpful. "This line
  could cause arming without neutral throttle because X" is helpful.
- **Assume good faith.** A contributor who changes the arming logic is
  probably not malicious — they may not have understood the constraint.
  Explain the constraint, do not attack the contributor.
- **Do not merge under pressure.** A contributor who asks "why are you
  blocking my PR?" deserves a clear explanation, not a dismissal. If you
  cannot explain the concern, the concern may not be valid — take the time
  to understand it before responding.

### Hardware diversity

This project supports one hardware target (ESP32-C3 + CC2500 PA/LNA). Users
with other hardware may ask whether it works. The Code of Conduct applies to
these interactions:

- **Do not dismiss hardware outside the supported target.** "It only works
  on ESP32-C3, sorry" is fine. "Why would you even ask about ESP8266, that
  chip is garbage" is not.
- **Do not mock users for hardware choices.** A user with a different module
  or board is not wrong — they have a different setup. Help them if you can,
  point them to the docs if you cannot.

### Protocol disagreements

Protocol changes are high-risk (see
[CONTRIBUTING.md](CONTRIBUTING.md#protocol-changes)). Disagreements about
whether a change is safe or correct are expected and healthy. The Code of
Conduct applies:

- **Critique the change, not the person.** "This breaks receiver compatibility
  because X" is a technical critique. "You obviously don't understand the
  protocol" is a personal attack.
- **Cite references.** If you disagree with a protocol change, point to the
  MPM reference or the datasheet. If you cannot cite a source, say so — the
  disagreement may be a matter of interpretation, not fact.
- **Do not close a PR without explanation.** If a protocol PR is rejected,
  the maintainer explains why in the PR comments. Silent closure is not
  acceptable.

### Beginners

This project is a good entry point for people who want to learn embedded
development, RF, or open-source contribution. Beginners may ask questions
that seem obvious to experienced developers. The Code of Conduct applies:

- **Answer questions, do not mock them.** "How do I flash this?" is a valid
  question. "Read the README" is a valid answer if the README contains the
  answer. "Why don't you just read the README, it's not hard" is not.
- **Do not gatekeep.** "This is not for beginners" is not a valid response
  to a beginner. If the project requires knowledge the contributor does not
  have, point them to resources. Do not tell them they do not belong.
- **Give actionable feedback.** "Your PR is bad" is not helpful. "Your PR
  does X, but the project expects Y because Z" is helpful.

### Language and translation

The project's primary language is English. Contributors may not be native
English speakers. The Code of Conduct applies:

- **Do not mock non-native English.** Grammar mistakes, awkward phrasing,
  and vocabulary errors are not grounds for dismissal or ridicule.
- **Do not require English fluency for contribution.** A PR that changes
  code correctly is valuable regardless of the PR description's grammar.
- **Translate if you can.** If you understand the contributor's language
  and can help clarify, do so. If you do not, ask for clarification in
  English rather than ignoring the contribution.

### Attribution and credit

Contributors deserve credit for their work. The Code of Conduct applies:

- **Do not remove contributor credit.** Commit authorship, PR authorship,
  and CHANGELOG attribution must be preserved. If a change is based on
  someone else's work, credit them in the commit or PR description.
- **Do not take credit for others' work.** If you submit a PR based on a
  closed PR, an issue, or an external source, acknowledge the source.
- **Do not use contributions as a platform.** PRs and issues are for the
  project, not for self-promotion. A PR description that is mostly links
  to your blog or YouTube channel is not a contribution.

### Conflicts of interest

If you have a financial or personal interest in a feature, disclose it in
the PR or issue:

- **Commercial interest** — you sell hardware or software related to this
  project. Disclose it. The project does not accept sponsorship for specific
  features, but disclosure allows the community to evaluate the proposal.
- **Competing project** — you maintain a fork or a competing project.
  Disclose it. Contributions are welcome, but reviews may be more critical
  if there is a conflict.

## Attribution

This Code of Conduct is adapted from the
[Contributor Covenant](https://www.contributor-covenant.org), version 2.1,
available at
[https://www.contributor-covenant.org/version/2/1/code_of_conduct.html](https://www.contributor-covenant.org/version/2/1/code_of_conduct.html).

The Community Impact Guidelines were inspired by
[Mozilla's code of conduct enforcement ladder](https://github.com/mozilla/diversity).

For answers to common questions about this code of conduct, see the FAQ at
[https://www.contributor-covenant.org/faq](https://www.contributor-covenant.org/faq).
Translations are available at
[https://www.contributor-covenant.org/translations](https://www.contributor-covenant.org/translations).

---

## References

- [Contributor Covenant](https://www.contributor-covenant.org/) — the
  upstream specification
- [Contributor Covenant FAQ](https://www.contributor-covenant.org/faq) —
  answers to common questions
- [Contributor Covenant v2.1 full text](https://www.contributor-covenant.org/version/2/1/code_of_conduct/) —
  the source text for the first half of this document
- [Mozilla enforcement ladder](https://github.com/mozilla/diversity) —
  the inspiration for the enforcement guidelines
- [CONTRIBUTING.md](CONTRIBUTING.md) — coding standards, review process,
  and safety-critical code requirements
- [README.md](README.md) — project overview
- [LICENSE](LICENSE) — GPLv3 license text