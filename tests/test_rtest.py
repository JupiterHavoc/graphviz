#!/usr/bin/env python3

"""
Older Graphviz regression test suite that has been encapsulated

This script can now be run as a standalone program to manage
a local baseline output files in a "local baseline directory"
(either ./local_baseline, or $GV_TEST_BASELINE) which can
be used to override more general baselines which often don't
match outputs when these tests are run.

See the project file `../DEVELOPERS.md` for more about using local baselines.

When this script is run (with an environment like that used to run
tests), the following options are used to select actions:
    --create-baseline      Create and populate the local baseline directory
                           using the currently visible Graphviz installation.
    --check-baseline       Superficial check for that directory and files
    --remove-baseline      Delete the directory

The struct 'Case' describes each test case in the list 'TESTS'
below.  The 'xfail' attribute in that struct is now an enum 'XFail',
which helps to avoid "too many instance attributes" by combining
'xfail' and 'strict' attributes, but also allows specifying different
override behavior in the presence of a local baseline:
    XFAIL.FALSE  = should always Succeed (no XFAIL)
    XFAIL.STRICT = must always fail without a local baseline,
             but should succeed with a local baseline
    XFAIL.WEAK = will weakly xfail without a local baseline,
             but should succeed with a local baseline.
    XFAIL.MAYBE = xfail(strict=False) even with local baseline
    XFAIL.ALWAYS = xfail(strict=True) even with local baseline

When adding a new test case, be sure to use the index parameter to
ensure that the test output file is unique (if there are other tests
with the same base name and output type).

TODO:
 Report differences with shared version and with new output.

"""

import argparse
import enum
import io
import os
import platform
import re
import shlex
import shutil
import sys
import warnings
from dataclasses import dataclass
from functools import cache
from pathlib import Path
from subprocess import CalledProcessError
from typing import Optional

import pytest

sys.path.append(os.path.dirname(__file__))
from gvtest import is_macos, run  # pylint: disable=wrong-import-position

# Test specifications
GRAPHDIR = Path(__file__).parent / "graphs"
# Directory of input graphs and data
OUTHTML = Path("nhtml")  # Directory for html test report
# Local baselines dir
MY_DIR = Path(__file__).resolve().parent
DEFAULT_LOCAL_BASELINE_DIR = "local_baseline"


def get_local_baseline_path(current_dir: Path, verbose: bool) -> Optional[Path]:
    """
    Find and return the local baseline path, if valid.

    Any returned path either does not exist or is a directory, and its
    parent directory exists.

    If GV_TEST_BASELINE specifies an appropriate path, it is
    returned.  If it specifies an invalid location, error messages are
    printed and None is returned.

    Otherwise, a default (current_dir/"local_baseline") is used.  If
    that is infeasible then None is returned (after writing error
    messages, if verbose is set).  Otherwise the default is
    feasible, so it is returned.

    Args:
         verbose: Generate extra error messages.
    Return:
        The Path to the local_baseline location, or an empty Path.
    """
    if "GV_TEST_BASELINE" in os.environ:
        local_baseline_path = Path(os.environ["GV_TEST_BASELINE"]).resolve()
        if not local_baseline_path.parent.is_dir():
            print(
                "Error: Env var GV_TEST_BASELINE specifies a location ("
                + f"{local_baseline_path}) which has not parent directory",
                file=sys.stderr,
            )
            return None
        if local_baseline_path.exists() and not local_baseline_path.is_dir():
            print(
                "Error: Env var GV_TEST_BASELINE specifies"
                + f" a location {local_baseline_path.parent} which exists"
                + " but is not a directory",
                file=sys.stderr,
            )
            return None
    else:
        local_baseline_path = current_dir / DEFAULT_LOCAL_BASELINE_DIR

    if not local_baseline_path.parent.is_dir():
        if verbose:
            print(
                f"Error: Directory {local_baseline_path.parent} is missing.",
                file=sys.stderr,
            )
        return None
    if verbose:
        print(f"Local baseline path is {local_baseline_path}", file=sys.stderr)
    return local_baseline_path


@cache
def check_baseline(verbose: bool) -> bool:
    """
    Check whether local baseline output files are there.

    Return false if directory doesn't exist, or if any expected baseline
    output files within it are missing.  Return true otherwise.

    If verbose is set, output error messages that are useful when
    run standalone but not during testing.

    Args:
        verbose: print error messages

    Return:
        True if all local reference output files can be found.
    """
    local_baseline_path = get_local_baseline_path(MY_DIR, verbose)

    if local_baseline_path is None:
        return False

    count = 0
    for c in TESTS:
        if c.xfail:
            outfile = genOutname(c.name, c.algorithm, c.format, c.index)
            if not (local_baseline_path / outfile).is_file():
                if verbose:
                    # Print a message about the first few missing files
                    print(
                        "Error: Reference test output file"
                        + f" {local_baseline_path/outfile} not found.\n",
                        file=sys.stderr,
                    )
                    count += 1
                    if count > 3:
                        #
                        print(
                            "Error: Too many missing reference files, giving up.",
                            file=sys.stderr,
                        )
                        return False
                else:
                    # if we are not printing messages, just exit immediately
                    return False
    if count > 0:
        # found at least one missing file,
        return False
    if verbose:
        print(
            f"Directory {local_baseline_path} exists with "
            + "all expected output files"
        )
    return True


class XFail(str, enum.Enum):
    """
    Designator for whether test should be marked as
    xfail, and if so, whether it is strict or not.

    This combines xfail and strict flags to avoid a
    pylint error "too many instance attributes" on Case.

    Note that with a local baseline, all tests are expected
    to pass unless marked as "ALWAYS".
    """

    FALSE = "False"  # always expected to pass
    WEAK = "True"  # xfail (non-strict) without local baseline
    STRICT = "Strict"  # xfail (strict) without local baseline
    MAYBE = "Maybe"  # expected to fail (non-strict), even with local baseline
    ALWAYS = "Always"  # expected to fail (strict), even with local baseline


@dataclass
class Case:
    """test case struct"""

    name: str
    input: Path
    algorithm: str
    format: str
    flags: list[str]
    # index is needed to distinguish conflicting output filenames
    index: int = 0
    xfail: XFail = True  # is this test case expected to fail?


TESTS: list[Case] = [
    Case("trivial", Path("trivial.gv"), "dot", "gv", [], xfail=XFail.FALSE),
    Case(
        "shapes",
        Path("shapes.gv"),
        "dot",
        "gv",
        [],
        xfail=(
            XFail.STRICT
            if (is_macos() or platform.system() == "Windows")
            else XFail.FALSE
        ),
    ),
    Case("shapes", Path("shapes.gv"), "dot", "ps", []),
    Case("crazy", Path("crazy.gv"), "dot", "png", []),
    Case("crazy", Path("crazy.gv"), "dot", "ps", []),
    Case("arrows", Path("arrows.gv"), "dot", "gv", []),
    Case("arrows", Path("arrows.gv"), "dot", "ps", []),
    Case("arrowsize", Path("arrowsize.gv"), "dot", "png", []),
    Case("center", Path("center.gv"), "dot", "ps", []),
    Case("center", Path("center.gv"), "dot", "png", ["-Gmargin=1"]),
    # color encodings
    # multiple edge colors
    Case("color", Path("color.gv"), "dot", "png", []),
    Case("color", Path("color.gv"), "dot", "png", ["-Gbgcolor=lightblue"], 1),
    Case("decorate", Path("decorate.gv"), "dot", "png", []),
    Case("record", Path("record.gv"), "dot", "gv", []),
    Case("record", Path("record.gv"), "dot", "ps", []),
    Case("html", Path("html.gv"), "dot", "gv", []),
    Case("html", Path("html.gv"), "dot", "ps", []),
    Case("html2", Path("html2.gv"), "dot", "gv", []),
    Case("html2", Path("html2.gv"), "dot", "ps", []),
    Case("html2", Path("html2.gv"), "dot", "svg", []),
    Case("pslib", Path("pslib.gv"), "dot", "ps", ["-lgraphs/sdl.ps"]),
    Case("user_shapes", Path("user_shapes.gv"), "dot", "ps", []),
    # dot png - doesn't work: Warning: No loadimage plugin for "gif:cairo"
    Case("user_shapes", Path("user_shapes.gv"), "dot", "png:gd", []),
    # bug - the epsf version has problems
    Case(
        "ps_user_shapes",
        Path("ps_user_shapes.gv"),
        "dot",
        "ps",
        ["-Nshapefile=graphs/dice.ps"],
        xfail=XFail.FALSE,
    ),
    Case("colorscheme", Path("colorscheme.gv"), "dot", "ps", []),
    Case("colorscheme", Path("colorscheme.gv"), "dot", "png", []),
    Case("compound", Path("compound.gv"), "dot", "gv", []),
    Case("dir", Path("dir.gv"), "dot", "ps", []),
    Case("clusters", Path("clusters.gv"), "dot", "ps", []),
    Case("clusters", Path("clusters.gv"), "dot", "png", []),
    Case(
        "clustlabel",
        Path("clustlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=t", "-Glabeljust=r"],
        0,
    ),
    Case(
        "clustlabel",
        Path("clustlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=b", "-Glabeljust=r"],
        1,
    ),
    Case(
        "clustlabel",
        Path("clustlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=t", "-Glabeljust=l"],
        2,
    ),
    Case(
        "clustlabel",
        Path("clustlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=b", "-Glabeljust=l"],
        3,
    ),
    Case(
        "clustlabel",
        Path("clustlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=t", "-Glabeljust=c"],
        4,
    ),
    Case(
        "clustlabel",
        Path("clustlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=b", "-Glabeljust=c"],
        5,
    ),
    Case("clustlabel", Path("clustlabel.gv"), "dot", "ps", ["-Glabelloc=t"], 6),
    Case("clustlabel", Path("clustlabel.gv"), "dot", "ps", ["-Glabelloc=b"], 7),
    Case(
        "rootlabel",
        Path("rootlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=t", "-Glabeljust=r"],
        0,
    ),
    Case(
        "rootlabel",
        Path("rootlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=b", "-Glabeljust=r"],
        1,
    ),
    Case(
        "rootlabel",
        Path("rootlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=t", "-Glabeljust=l"],
        2,
    ),
    Case(
        "rootlabel",
        Path("rootlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=b", "-Glabeljust=l"],
        3,
    ),
    Case(
        "rootlabel",
        Path("rootlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=t", "-Glabeljust=c"],
        4,
    ),
    Case(
        "rootlabel",
        Path("rootlabel.gv"),
        "dot",
        "ps",
        ["-Glabelloc=b", "-Glabeljust=c"],
        5,
    ),
    Case("rootlabel", Path("rootlabel.gv"), "dot", "ps", ["-Glabelloc=t"], 6),
    Case("rootlabel", Path("rootlabel.gv"), "dot", "ps", ["-Glabelloc=b"], 7),
    Case("layers", Path("layers.gv"), "dot", "ps", []),
    # check mode=hier
    Case("mode", Path("mode.gv"), "neato", "ps", ["-Gmode=KK"]),
    Case("mode", Path("mode.gv"), "neato", "ps", ["-Gmode=hier"], 1),
    Case("mode", Path("mode.gv"), "neato", "ps", ["-Gmode=hier", "-Glevelsgap=1"], 2),
    Case("model", Path("mode.gv"), "neato", "ps", ["-Gmodel=circuit"]),
    Case(
        "model",
        Path("mode.gv"),
        "neato",
        "ps",
        ["-Goverlap=false", "-Gmodel=subset"],
        1,
    ),
    # cairo versions have problems
    Case("nojustify", Path("nojustify.gv"), "dot", "png", []),
    Case("nojustify", Path("nojustify.gv"), "dot", "png:gd", []),
    Case("nojustify", Path("nojustify.gv"), "dot", "ps", []),
    Case("nojustify", Path("nojustify.gv"), "dot", "ps:cairo", []),
    # bug
    Case("ordering", Path("ordering.gv"), "dot", "gv", ["-Gordering=in"]),
    Case("ordering", Path("ordering.gv"), "dot", "gv", ["-Gordering=out"], 1),
    Case("overlap", Path("overlap.gv"), "neato", "gv", ["-Goverlap=false"]),
    Case("overlap", Path("overlap.gv"), "neato", "gv", ["-Goverlap=scale"], 1),
    Case("pack", Path("pack.gv"), "neato", "gv", []),
    Case("pack", Path("pack.gv"), "neato", "gv", ["-Gpack=20"], 1),
    Case("pack", Path("pack.gv"), "neato", "gv", ["-Gpackmode=graph"], 2),
    Case("page", Path("mode.gv"), "neato", "ps", ["-Gpage=8.5,11"]),
    Case("page", Path("mode.gv"), "neato", "ps", ["-Gpage=8.5,11", "-Gpagedir=TL"], 1),
    Case("page", Path("mode.gv"), "neato", "ps", ["-Gpage=8.5,11", "-Gpagedir=TR"], 2),
    # pencolor, fontcolor, fillcolor
    Case("colors", Path("colors.gv"), "dot", "ps", []),
    Case("polypoly", Path("polypoly.gv"), "dot", "ps", []),
    Case("polypoly", Path("polypoly.gv"), "dot", "png", []),
    Case("ports", Path("ports.gv"), "dot", "gv", []),
    Case("radius", Path("radius.gv"), "dot", "gv", [], xfail=XFail.FALSE),
    Case("rotate", Path("crazy.gv"), "dot", "png", ["-Glandscape"]),
    Case("rotate", Path("crazy.gv"), "dot", "ps", ["-Glandscape"]),
    Case("rotate", Path("crazy.gv"), "dot", "png", ["-Grotate=90"], 1),
    Case("rotate", Path("crazy.gv"), "dot", "ps", ["-Grotate=90"], 1),
    Case("rankdir", Path("crazy.gv"), "dot", "gv", ["-Grankdir=LR"]),
    Case("rankdir", Path("crazy.gv"), "dot", "gv", ["-Grankdir=BT"], 1),
    Case("rankdir", Path("crazy.gv"), "dot", "gv", ["-Grankdir=RL"], 2),
    Case("url", Path("url.gv"), "dot", "ps2", []),
    Case("url", Path("url.gv"), "dot", "svg", ["-Gstylesheet=stylesheet"]),
    Case("url", Path("url.gv"), "dot", "imap", []),
    Case("url", Path("url.gv"), "dot", "cmapx", []),
    Case("url", Path("url.gv"), "dot", "imap_np", []),
    Case("url", Path("url.gv"), "dot", "cmapx_np", []),
    Case(
        "viewport", Path("viewport.gv"), "neato", "png", ["-Gviewport=300,300", "-n2"]
    ),
    Case("viewport", Path("viewport.gv"), "neato", "ps", ["-Gviewport=300,300", "-n2"]),
    Case(
        "viewport",
        Path("viewport.gv"),
        "neato",
        "png",
        ["-Gviewport=300,300,1,200,620", "-n2"],
        1,
    ),
    Case(
        "viewport",
        Path("viewport.gv"),
        "neato",
        "ps",
        ["-Gviewport=300,300,1,200,620", "-n2"],
        1,
    ),
    Case(
        "viewport",
        Path("viewport.gv"),
        "neato",
        "png",
        ["-Gviewport=300,300,2,200,620", "-n2"],
        2,
    ),
    Case(
        "viewport",
        Path("viewport.gv"),
        "neato",
        "ps",
        ["-Gviewport=300,300,2,200,620", "-n2"],
        2,
    ),
    Case("rowcolsep", Path("rowcolsep.gv"), "dot", "gv", ["-Gnodesep=0.5"]),
    Case("rowcolsep", Path("rowcolsep.gv"), "dot", "gv", ["-Granksep=1.5"], 1),
    Case("size", Path("mode.gv"), "neato", "ps", ["-Gsize=5,5"]),
    Case("size", Path("mode.gv"), "neato", "png", ["-Gsize=5,5"]),
    # size with !
    Case("size_ex", Path("root.gv"), "dot", "ps", ["-Gsize=6,6!"]),
    Case("size_ex", Path("root.gv"), "dot", "png", ["-Gsize=6,6!"]),
    Case("dotsplines", Path("size.gv"), "dot", "gv", ["-Gsplines=line"]),
    Case("dotsplines", Path("size.gv"), "dot", "gv", ["-Gsplines=polyline"], 1),
    Case(
        "neatosplines",
        Path("overlap.gv"),
        "neato",
        "gv",
        ["-Goverlap=false", "-Gsplines"],
    ),
    Case(
        "neatosplines",
        Path("overlap.gv"),
        "neato",
        "gv",
        ["-Goverlap=false", "-Gsplines=polyline"],
        1,
    ),
    Case("style", Path("style.gv"), "dot", "ps", []),
    Case("style", Path("style.gv"), "dot", "png", []),
    # edge clipping
    Case("edgeclip", Path("edgeclip.gv"), "dot", "gv", []),
    # edge weight
    Case("weight", Path("weight.gv"), "dot", "gv", []),
    Case("root", Path("root.gv"), "twopi", "gv", []),
    Case("cairo", Path("cairo.gv"), "dot", "ps:cairo", []),
    Case("cairo", Path("cairo.gv"), "dot", "png:cairo", []),
    Case("cairo", Path("cairo.gv"), "dot", "svg:cairo", []),
    Case("flatedge", Path("flatedge.gv"), "dot", "gv", []),
    Case("nestedclust", Path("nestedclust.gv"), "dot", "gv", []),
    Case("rd_rules", Path("rd_rules.gv"), "dot", "png", []),
    Case("sq_rules", Path("sq_rules.gv"), "dot", "png", []),
    Case("fdp_clus", Path("fdp.gv"), "fdp", "png", []),
    Case("japanese", Path("japanese.gv"), "dot", "png", []),
    Case("russian", Path("russian.gv"), "dot", "png", []),
    Case("AvantGarde", Path("AvantGarde.gv"), "dot", "png", []),
    Case("AvantGarde", Path("AvantGarde.gv"), "dot", "ps", []),
    Case("Bookman", Path("Bookman.gv"), "dot", "png", []),
    Case("Bookman", Path("Bookman.gv"), "dot", "ps", []),
    Case("Helvetica", Path("Helvetica.gv"), "dot", "png", []),
    Case("Helvetica", Path("Helvetica.gv"), "dot", "ps", []),
    Case("NewCenturySchlbk", Path("NewCenturySchlbk.gv"), "dot", "png", []),
    Case("NewCenturySchlbk", Path("NewCenturySchlbk.gv"), "dot", "ps", []),
    Case("Palatino", Path("Palatino.gv"), "dot", "png", []),
    Case("Palatino", Path("Palatino.gv"), "dot", "ps", []),
    Case("Times", Path("Times.gv"), "dot", "png", []),
    Case("Times", Path("Times.gv"), "dot", "ps", []),
    Case("ZapfChancery", Path("ZapfChancery.gv"), "dot", "png", []),
    Case("ZapfChancery", Path("ZapfChancery.gv"), "dot", "ps", []),
    Case("ZapfDingbats", Path("ZapfDingbats.gv"), "dot", "png", []),
    Case("ZapfDingbats", Path("ZapfDingbats.gv"), "dot", "ps", []),
    Case("xlabels", Path("xlabels.gv"), "dot", "png", []),
    Case("xlabels", Path("xlabels.gv"), "neato", "png", []),
    Case("sides", Path("sides.gv"), "dot", "ps", []),
]


def do_diff(output: Path, reference: Path, fmt):
    """
    Compare old and new output and report if different.

    Args:
        output: File generated during this test run
        reference: Golden copy to compare against
    """
    F = fmt.split(":")[0]
    if F in ["ps", "ps2"]:
        with open(output, "rt", encoding="latin-1") as src:
            dst1 = io.StringIO()
            done_setup = False
            for line in src:
                if done_setup:
                    dst1.write(line)
                else:
                    done_setup = re.match(r"%%End.*Setup", line) is not None

        with open(reference, "rt", encoding="latin-1") as src:
            dst2 = io.StringIO()
            done_setup = False
            for line in src:
                if done_setup:
                    dst2.write(line)
                else:
                    done_setup = re.match(r"%%End.*Setup", line) is not None

        assert dst1.getvalue() == dst2.getvalue()
    elif F == "svg":
        with open(output, "rt", encoding="utf-8") as f:
            a = re.sub(r"^<!--[^>]*-->$", "", f.read(), flags=re.MULTILINE)
        with open(reference, "rt", encoding="utf-8") as f:
            b = re.sub(r"^<!--[^>]*-->$", "", f.read(), flags=re.MULTILINE)
        assert a.strip() == b.strip()
    elif F == "png":
        OUTHTML.mkdir(exist_ok=True)
        run("diffimg", output, reference, OUTHTML / f"dif_{reference.name}")
    else:
        with open(reference, "rt", encoding="utf-8") as a, open(
            output, "rt", encoding="utf-8"
        ) as b:
            assert a.read().strip() == b.read().strip()


def genOutname(name, alg, fmt, index: int):
    """
    Generate output file name

    Args:
        name: Name of the current test case.
        alg: Algorithm (-K).
        fmt: Format (-T). If format ends in :*, remove this, change the colons to
            underscores, and append to basename.
        index: A number to discriminate test cases that are otherwise indistinguishable.
    """
    fmt_split = fmt.split(":")
    if len(fmt_split) >= 2:
        outfile_ext = fmt_split[0]
        plugin_fmt = f'_{"_".join(fmt_split[1:])}'
    else:
        outfile_ext = fmt
        plugin_fmt = ""

    suffix = "" if index == 0 else str(index)

    outfile = f"{name}_{alg}{plugin_fmt}{suffix}.{outfile_ext}"
    return outfile


def gen_test_cmd(
    algorithm: str, format: str, flags: list[str], outfile: Path, infile: Path
):
    """
    Generate a dot command, as an array of strings, from its components

    Args:
        algorithm: Algorithm (-K).
        format: Format (parameter to -T).
        flags: Array of flags to add to the command line.
        index: A number to discriminate test cases that are otherwise indistinguishable.
        outfile: output file.
        infile: input file
    """
    return ["dot", f"-K{algorithm}", f"-T{format}"] + flags + ["-o", outfile, infile]


@pytest.mark.parametrize(
    "name,input,algorithm,format,flags,index,xfail",
    (
        pytest.param(
            c.name,
            c.input,
            c.algorithm,
            c.format,
            c.flags,
            c.index,
            c.xfail,
            marks=(
                pytest.mark.xfail(strict=c.xfail == XFail.STRICT)
                if (c.xfail != XFail.FALSE) and not check_baseline(False)
                else ()
            ),
        )
        for c in TESTS
    ),
)
def test_graph(
    name: str,
    input: Path,
    algorithm: str,
    format: str,
    flags: list[str],
    index: int,
    xfail: str,
    tmp_path: Path,
):  # pylint: disable=too-many-arguments,too-many-positional-arguments
    """
    Run a single test.

    Args:
        tmp_path: Transient working directory, created by Pytest
    """
    args = [name, input, algorithm, format, flags, index, xfail, tmp_path]
    print(f"\n+ test_graph({', '.join(str(x) for x in args)})\n", flush=True)

    local_baseline_path = get_local_baseline_path(MY_DIR, False)

    os.chdir(MY_DIR)
    outfile = genOutname(name, algorithm, format, index)
    if (
        (xfail != XFail.FALSE)
        and local_baseline_path is not None
        and local_baseline_path.is_dir()
        and (local_baseline_path / outfile).is_file()
    ):
        ref_dir = local_baseline_path
    elif platform.system() == "Linux":
        ref_dir = MY_DIR / "linux.x86"
    elif platform.system() == "Darwin":
        ref_dir = MY_DIR / "macosx"
    elif platform.system() == "Windows":
        ref_dir = MY_DIR / "nshare"
    else:
        warnings.warn(f'Unrecognized system "{platform.system()}"')
        ref_dir = MY_DIR / "nshare"

    if input.suffix != ".gv":
        pytest.skip(f"Unknown graph spec, test {name} - ignoring")
    infile = GRAPHDIR / input

    outpath = tmp_path / outfile
    testcmd = gen_test_cmd(algorithm, format, flags, outpath, infile)
    # FIXME: Remove when https://gitlab.com/graphviz/graphviz/-/issues/1790 is
    # fixed
    if platform.system() == "Windows" and name == "ps_user_shapes":
        pytest.skip(
            f"Skipping test {name}: using PostScript shapefile "
            "because it fails with Windows builds (#1790)"
        )
    print(f"+ running: {shlex.join(str(x) for x in testcmd)}", flush=True)
    run(*testcmd)
    print(f"+ comparing: {outpath} {ref_dir}/{outfile}", flush=True)
    do_diff(outpath, ref_dir / outfile, format)


def remove_baseline() -> bool:
    """
    Remove baseline directory and contents.

    If nonexistent or an error, prints out an error message and returns False.

    Return:
        False if baseline directory does not exist or there is an error.
    """
    local_baseline_path = get_local_baseline_path(MY_DIR, True)

    if local_baseline_path is None:
        # We already wrote some error in get_local_baseline_path()
        return False

    try:
        shutil.rmtree(local_baseline_path)
        print(f"Removed dir {local_baseline_path}")
    except FileNotFoundError:
        print(
            f"Warning: Directory {local_baseline_path} does not exist; no need to remove.",
            file=sys.stderr,
        )
        return False
    except PermissionError as e:
        print(
            f"Error: Permission denied when removing '{local_baseline_path}'. Details: {e}"
        )
        return False
    except OSError as e:
        print(
            f"Error: An OS error occurred while removing '{local_baseline_path}': {e}"
        )
        return False
    return True


def create_baseline(force: bool) -> bool:
    """
    Run dot to generate all test baselines.

    Will try to catch errors and print them

    Args:
        force: Continue even if the baseline directory already exists.

    Return:
        False if baseline directory already exists.
    """
    local_baseline_path = get_local_baseline_path(MY_DIR, True)

    if local_baseline_path is None:
        return False

    os.chdir(MY_DIR)
    if local_baseline_path.exists() and not force:
        print(
            f"Error: {local_baseline_path} exists. Aborting!\n"
            + "Rerun with '--force' parameter to continue.\n"
            + f"Or erase all baselines by running '{__file__} "
            + "--remove-baseline' before trying to create.",
            file=sys.stderr,
        )
        return False

    local_baseline_path.mkdir(exist_ok=force)

    success = True
    for c in TESTS:
        if (c.xfail != XFail.STRICT) and c.input.suffix == ".gv":
            infile = GRAPHDIR / c.input
            outfile = genOutname(c.name, c.algorithm, c.format, c.index)
            outpath = local_baseline_path / outfile
            if outpath.exists() and not force:
                print(
                    f"Error: {outpath} exists. "
                    + "Do you need an index for this TESTS Case?",
                    file=sys.stderr,
                )
                success = False
                continue
            testcmd = gen_test_cmd(c.algorithm, c.format, c.flags, outpath, infile)
            try:
                run(*testcmd)
            except OSError as e:
                print("Test command failed:", e, file=sys.stderr)
                print(
                    f"Failed command was: {shlex.join(str(x) for x in testcmd)}",
                    file=sys.stderr,
                )
                success = False
            except CalledProcessError as e:
                print("Test command failed:", e, file=sys.stderr)
                print(
                    f"Failed command was: {shlex.join(str(x) for x in testcmd)}",
                    file=sys.stderr,
                )
                success = False
    return success


def main(args: list[str]) -> int:
    """entry point"""

    # parse command line options
    parser = argparse.ArgumentParser(
        description=f"""
        Manage local baseline for xfailing tests in this file.

        Baseline files are stored in the {DEFAULT_LOCAL_BASELINE_DIR}
        directory in the same directory as this script, unless a
        environment variable 'GV_TEST_BASELINE' is provided
        """,
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="With --create-baseline, overwrite any existing baseline files.",
    )
    exclusive_group = parser.add_mutually_exclusive_group(required=True)
    exclusive_group.add_argument(
        "--create-baseline",
        action="store_true",
        help="create the local baseline",
    )
    exclusive_group.add_argument(
        "--remove-baseline",
        action="store_true",
        help="remove the local baseline",
    )
    exclusive_group.add_argument(
        "--check-baseline",
        action="store_true",
        help="check whether local baseline files exist",
    )
    options = parser.parse_args(args[1:])

    if options.create_baseline:
        if not create_baseline(options.force):
            print("Creation failed!!", file=sys.stderr)
            return -1

    if options.remove_baseline:
        remove_baseline()

    if options.check_baseline:
        if not check_baseline(True):
            return 2

    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
