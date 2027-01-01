#!/usr/bin/env python3
"""usage_report - what the player's time and presses go to.

    usage_report.py usage.log [...]

The game writes usage.log while the setting "Usage Log" is 1
(include/Game/usagelog.h). A visit of a window lasts until it closes, and its
presses and time are those while it is on top:

    open town ........ open split .. close split ...... close town
    |-- town's time --|-- split's --|-- town's time ----|

A pause of more than a minute counts as a minute: nobody is there.
"""
import collections
import datetime
import re
import sys

LONGEST_PAUSE = 60000    # milliseconds
PRESSES = ('click', 'right', 'key', 'type', 'step')

WINDOWS = {
    'TAdventureMapWindow': 'Adventure map', 'TTownScreenWindow': 'Town',
    'THeroScreenWindow': 'Hero', 'TSwapWindow': 'Hero exchange',
    'TSplitWindow': 'Split', 'TCombatWindow': 'Battle',
    'TGarrisonWindow': 'Garrison', 'type_monster_join_window': 'Creatures join',
    'TRecruitWindow': 'Recruit', 'TCastleWindow': 'Castle',
    'THallWindow': 'Town hall', 'TSpellbookWindow': 'Spell book',
    'TViewArmyWindow': 'Creature', 'TOverviewWindow': 'Kingdom overview',
    'TViewWorldWindow': 'View World', 'TDialogBox': 'Message',
    'TMainMenu': 'Main menu', 'TTavernWindow': 'Tavern',
    'TSingleSelectionWindow': 'Games and maps', 'TGameTypeWindow': 'Kind of game',
    'TSystemOptionsWindow': 'System Options', 'TCombatOptionsWindow': 'Combat Options',
    'TOptionWindow': 'More Options', 'TAdventureOptionsWindow': 'Adventure options',
    'TQuestLogWindow': 'Quest log', 'TQuestPicturesWindow': 'Quest log, pictures', 'TLevelUpWindow': 'Level up',
    'TCombatResultsWindow': 'Battle results', 'TMageGuildWindow': 'Mage guild',
    'TTradeResourceWindow': 'Market', 'TBuyBuildWindow': 'Build',
    'TQuickHeroWindow': 'Hero, right button', 'TQuickTownWindow': 'Town, right button',
}

# The places that say more than a number. Army slots count as one.
#     window: [(first id, last id, name)]
TOWN_ARMY = [(101, 121, 'garrison slot'), (122, 123, 'garrison hero'),
             (124, 125, 'visiting hero'), (126, 146, "visitor's slot"),
             (152, 153, 'next town'), (154, 154, 'Split')]
GARRISON = [(101, 121, 'upper slot'), (126, 146, 'lower slot'), (154, 154, 'Split')]
PLACES = {
    'TTownScreenWindow': [(0, 43, 'building')] + TOWN_ARMY
                         + [(155, 157, 'town in the list'), (158, 158, 'hall'), (159, 159, 'fort')],
    'TGarrisonWindow': GARRISON,
    'type_monster_join_window': GARRISON,
    # The same order as ESwapRolloverWidgetId, swapmgr.h.
    'TSwapWindow': [(13, 19, 'left slot'), (20, 26, 'right slot'), (27, 64, 'artifact'),
                    (65, 71, 'left slot'), (72, 78, 'right slot'), (89, 98, 'backpack'),
                    (103, 104, 'Split'),
                    # exchangepanel.h
                    (310, 311, 'give army'), (312, 312, 'swap armies'),
                    (313, 314, 'give artifacts'), (315, 315, 'swap artifacts')],
    # castlepanel.h
    'TCastleWindow': [(144, 159, 'fewer or more'), (160, 160, 'recruit')],
    'THeroScreenWindow': [(68, 74, 'army slot'), (127, 127, 'Split'), (129, 129, 'Dismiss')],
    'TSplitWindow': [(4, 5, 'number'), (6, 6, 'slider'), (30720, 30721, 'Cancel'), (30722, 30722, 'OK')],
}

# By the scan code, in the rows of a keyboard.
KEYS = {1: 'Escape', 14: 'Backspace', 15: 'Tab', 28: 'Return', 57: 'Space', 72: 'Up', 73: 'Page Up',
        75: 'Left', 77: 'Right', 80: 'Down', 81: 'Page Down', 83: 'Delete'}
for first, row in (2, '1234567890'), (16, 'QWERTYUIOP'), (30, 'ASDFGHJKL'), (44, 'ZXCVBNM'):
    KEYS.update((first + i, letter) for i, letter in enumerate(row))


def class_name(mangled):
    """13TSwapWindow is TSwapWindow."""
    return re.sub(r'^\D*\d+', '', mangled) or mangled


class Visit:
    def __init__(self, window):
        self.window = window
        self.time = 0
        self.presses = 0


class Usage:
    def __init__(self):
        self.visits = []
        self.places = collections.Counter()
        self.devices = collections.Counter()
        self.splits = []
        # Of each split by hand: the presses and milliseconds since Split.
        self.jobs = []
        self.merges = 0
        self.days = 0
        self.starts = []

    def read(self, lines):
        stack = []
        last = None
        # The presses since Split, or since a click with Shift in its place.
        job = None
        device = 'mouse'
        for line in lines:
            words = line.split()
            # The last line of a game that was stopped may be cut short.
            if len(words) < 2 or not words[0].isdigit() or not line.endswith('\n'):
                continue
            time, name, rest = int(words[0]), words[1], words[2:]
            if name == 'start':
                stack, last, job = [], time, None
                self.starts.append(int(rest[0]))
                continue
            if stack and last is not None:
                stack[-1].time += min(max(time - last, 0), LONGEST_PAUSE)
            last = time
            if name == 'open':
                stack.append(Visit(class_name(rest[0])))
                self.visits.append(stack[-1])
            elif name == 'close':
                window = class_name(rest[0])
                for i in reversed(range(len(stack))):
                    if stack[i].window == window:
                        del stack[i]
                        break
            elif name == 'device':
                device = rest[0]
            elif name == 'day':
                # The main menu still has the day of no game.
                self.days += any(visit.window == 'TAdventureMapWindow' for visit in stack)
            elif name == 'split':
                source, before, after = map(int, rest)
                self.splits.append(abs(after - before) if before else min(after, source - after))
                if job:
                    self.jobs.append((len(job), time - job[0]))
                job = None
            elif name == 'merge':
                self.merges += 1
            elif name in PRESSES:
                self.devices[device] += 1
                if stack:
                    stack[-1].presses += 1
                    place = self.place(name, rest)
                    self.places[stack[-1].window, place] += 1
                    if place == 'Split' or place.endswith('+ Shift'):
                        job = []
                    if job is not None:
                        job.append(time)

    @staticmethod
    def place(name, rest):
        if name not in ('click', 'right'):
            if name == 'key':
                return 'key ' + KEYS.get(int(rest[1]), rest[1])
            return {'type': 'typing', 'step': 'focus step'}[name]
        number = int(rest[1])
        if number < 0:
            return 'nothing'
        found = next((text for first, last, text in PLACES.get(class_name(rest[0]), [])
                      if first <= number <= last), 'widget %d' % number)
        return found + (', right button' if name == 'right' else '') + (' + Shift' if 'shift' in rest[2:] else '')

    def report(self):
        if not self.visits:
            return 'Nothing was logged.\n'
        lines = []
        total = sum(visit.time for visit in self.visits) or 1
        presses = sum(visit.presses for visit in self.visits)
        since = datetime.datetime.fromtimestamp(self.starts[0], datetime.timezone.utc).date() if self.starts else '?'
        lines.append('%d starts since %s, %.1f hours, %d presses, %d days of the game'
                     % (len(self.starts), since, total / 3.6e6, presses, self.days))
        lines.append('Presses by device: ' + ', '.join('%s %d' % at for at in self.devices.most_common()))
        lines += ['', '%-22s %7s %6s %9s %9s %9s %9s' % ('Window', 'visits', 'time', 'minutes', 'presses',
                                                         's/visit', 'pr/visit')]
        groups = collections.defaultdict(list)
        for visit in self.visits:
            groups[visit.window].append(visit)
        for window, visits in sorted(groups.items(), key=lambda at: -sum(v.time for v in at[1])):
            time = sum(visit.time for visit in visits)
            count = sum(visit.presses for visit in visits)
            lines.append('%-22s %7d %5.1f%% %9.1f %9d %9.1f %9.1f'
                         % (WINDOWS.get(window, window)[:22], len(visits), 100 * time / total, time / 60000,
                            count, time / 1000 / len(visits), count / len(visits)))
        lines += ['', 'Pressed most:']
        for (window, place), count in self.places.most_common(20):
            lines.append('%7d  %s: %s' % (count, WINDOWS.get(window, window), place))
        ones = sum(1 for size in self.splits if size == 1)
        lines += ['', 'Stacks split: %d, of them %d with a single creature. Merged by hand: %d.'
                  % (len(self.splits), ones, self.merges)]
        if self.jobs:
            lines.append('From Split to OK: %.1f presses and %.1f s on average; choosing the stack comes before.'
                         % (sum(count for count, _ in self.jobs) / len(self.jobs),
                            sum(time for _, time in self.jobs) / 1000 / len(self.jobs)))
        return '\n'.join(lines) + '\n'


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    usage = Usage()
    for path in sys.argv[1:]:
        with open(path, encoding='ascii', errors='replace') as log:
            usage.read(log)
    sys.stdout.write(usage.report())


if __name__ == '__main__':
    main()
