#!/usr/bin/env python3
"""Launch ChanDesk — lightweight native GTK3 4chan desktop browser."""

import sys
from chandesk.app import main


if __name__ == "__main__":
    sys.exit(main(sys.argv))
