# Security policy

FreeHEIC parses image and video files that come from anywhere, inside File Explorer and other programs, so decoder bugs can be security bugs.

**Please report vulnerabilities privately** using GitHub's *Report a vulnerability* button on the Security tab of this repository, not as a public issue. Include the file that triggers the problem if you can. You'll get a reply within a week.

Bugs inside libheif or libde265 themselves should also be reported upstream; we'll update the pinned versions once a fix is released.

## Hardening already in place

- Malformed files are rejected without crashing; the parsing code is fuzzed with AddressSanitizer and UndefinedBehaviorSanitizer on every change.
- Images over 256 megapixels (64 MP in 32-bit apps) are refused.
- No C++ exception can cross a COM boundary into the host process.
- The thumbnail handler runs in Windows' isolated thumbnail process, not in Explorer itself.
