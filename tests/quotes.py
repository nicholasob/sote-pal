"""The tests quote the source by address, so that a new name changes no test.

named("D_800E2330 = 3;") is the quote with the names that the source uses today. addressed() turns
the names in a message back into addresses.
"""
import csv
import re

from rom import ROOT
from variables import NAMES

with (ROOT / "docs/items.tsv").open(encoding="utf-8", newline="") as f:
    SYMBOLS = {row["id"]: row["symbol"] for row in csv.DictReader(f, delimiter="\t")} | NAMES
ADDRESSES = {name: address for address, name in SYMBOLS.items()}


def named(quote):
    return re.sub(r"\w+", lambda m: SYMBOLS.get(m[0], m[0]), quote)


def addressed(message):
    return re.sub(r"\w+", lambda m: ADDRESSES.get(m[0], m[0]), message)
