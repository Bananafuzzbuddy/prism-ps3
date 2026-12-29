"""Make the download for a release: out/Prism_<version>.zip, holding the terms FIRST, then the .pkg.
    python3 mk_release.py <app dir>
The zip is what goes on the GitHub release page (never the bare .pkg), so that the terms travel with
every copy. It also writes out/RELEASE_NOTES_<version>.md: the text for the release page, which
starts with the terms and the sentence that downloading means agreeing to them."""
import os
import re
import sys
import zipfile

app = sys.argv[1]
# the release version is the non-test APP_VERSION branch (test builds, e.g. card1 / patch-fetch, may carry an
# older number with "test"/"TEST" in the string; take the real release one, not just the first match).
# a session 12-22: refuse when the non-test branches disagree, so a header carrying two different release
# numbers can't silently pick the first one.
_vh = open(os.path.join(app, "src", "version.h")).read()
_rel = [v for v in re.findall(r'APP_VERSION\s+"([^"]+)"', _vh) if "test" not in v.lower()]
if not _rel:
    sys.exit("no non-test APP_VERSION in version.h")
_nums = sorted({re.match(r"[0-9.]+", v).group(0) for v in _rel})
if len(_nums) != 1:
    sys.exit("the non-test APP_VERSION branches disagree: %s" % _nums)
ver = _nums[0]
terms = open(os.path.join(app, "TERMS.md"), encoding="utf-8").read()
pkg = os.path.join(app, "out", "prism_app_%s.pkg" % ver)
if not os.path.exists(pkg):
    sys.exit("no %s: build that version first" % pkg)
tv = re.search(r"terms of use \(version (\d+)\)", terms).group(1)
code = re.search(r"#define TERMS_VER\s+(\d+)", open(os.path.join(app, "src", "help.h")).read()).group(1)
if tv != code:
    sys.exit("TERMS.md is version %s but the app asks for version %s (src/help.h): make them agree" % (tv, code))

out = os.path.join(app, "out", "Prism_%s.zip" % ver)
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    # "0 - " sorts the terms above everything else in the zip
    z.writestr("0 - READ FIRST - TERMS.txt", terms)
    z.writestr("1 - HOW TO INSTALL.txt", open(os.path.join(app, "INSTALL.md"), encoding="utf-8").read())
    z.write(pkg, "Prism_%s.pkg" % ver)
    # 0.99 (Bananafuzzbuddy 12-29): the full feature list goes with every copy, as plain text (from app/repo/FEATURES.md)
    ft = open(os.path.join(app, "repo", "FEATURES.md"), encoding="utf-8").read()
    if "(%s)" % ver not in ft.split("\n", 1)[0]:
        sys.exit("app/repo/FEATURES.md is not version %s's" % ver)
    BLOB = "https://github.com/Bananafuzzbuddy/prism-ps3/blob/main/"
    ft = re.sub(r"\[([^\]]+)\]\((https?://[^)]+)\)", r"\1 (\2)", ft)
    ft = re.sub(r"\[([^\]]+)\]\(([A-Z_]+\.md[^)]*)\)", lambda m: "%s (%s%s)" % (m.group(1), BLOB, m.group(2)), ft)
    ft = re.sub(r"^#+ ", "", ft.replace("**", "").replace("`", ""), flags=re.M)
    z.writestr("2 - ALL FEATURES.txt", ft)
    # GPL-3.0: the licence and the credits go with every copy; the source is the repository
    z.writestr("LICENSE.txt", open(os.path.join(app, "LICENSE"), encoding="utf-8").read())
    z.writestr("NOTICE.txt", open(os.path.join(app, "NOTICE.md"), encoding="utf-8").read())
    # 0.86: the package carries OPL for Prism (Prism OPL.iso, AFL-3.0); NOTICE.txt names this licence file
    z.write(os.path.join(app, "..", "opl", "LICENSE_OPL_AFL-3.0.txt"), "LICENSE_OPL_AFL-3.0.txt")

notes = os.path.join(app, "out", "RELEASE_NOTES_%s.md" % ver)
# 2026-11-27: a second run kept wiping the "what is new" text already written for this version: it is kept now
new = "(what is new goes here)"
if os.path.exists(notes):
    old = open(notes, encoding="utf-8").read()
    head = "## Prism %s\n\n" % ver
    if head in old and new not in old:
        a = old.index(head) + len(head)
        b = old.find("\n## ", a)
        new = old[a:b if b >= 0 else len(old)].strip()
# 1.00 on (Bananafuzzbuddy, 2026-11-27): every release thanks the testers, from ONE file (gh_release.py refuses notes without it)
thanks = open(os.path.join(app, "repo", "THANKS.md"), encoding="utf-8").read().strip()
with open(notes, "w", encoding="utf-8", newline="\n") as f:
    f.write("## Read this before you download\n\n")
    f.write("**By downloading `Prism_%s.zip` you agree to the terms of use below. "
            "If you do not agree, do not download it.**\n\n" % ver)
    f.write("\n".join(terms.splitlines()[5:]).strip() + "\n\n")
    f.write("## Prism %s\n\n%s\n\n" % (ver, new))
    f.write(thanks + "\n\n")
    f.write("## Licence and source\n\nGPL-3.0. The source of this exact version is this repository at the tag of the same "
            "name; `LICENSE.txt` and `NOTICE.txt` are in the zip.\n\n")
    f.write("## Installing\n\nUnzip, read `0 - READ FIRST - TERMS.txt`, copy `Prism_%s.pkg` to the console and "
            "install it with Package Manager. The first start shows the terms again and waits for X.\n" % ver)
    # 2026-12-13 (Bananafuzzbuddy): the donation link at the bottom of every release page, from ONE file (app/repo/support_link.txt)
    # 2026-12-20: support_link.txt is one link a line (Bananafuzzbuddy 12-17); join them as export_repo.py does
    support = " or ".join(open(os.path.join(app, "repo", "support_link.txt"), encoding="utf-8").read().split())
    f.write("\n## Support\n\nPrism is free. If it saved you some time and you want to say thanks: %s\n\n"
            "A tip is a gift. It buys no support, no features and no warranty: the terms apply either way.\n" % support)
print("made %s (%d bytes) and %s" % (out, os.path.getsize(out), notes))
