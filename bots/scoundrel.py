"""Connects a Python bot to the simulator. You don't need to change this file.

    play_rooms(score)    plays the plan with the highest score(table, plan) in every room
    play_moves(choose)   for full control: choose(table) returns one of table.moves, card by card

Any other language works too, since a bot is just a program that reads lines and writes lines.
The simulator sends one JSON object per line. {"new": true} starts a game and needs no answer.
Everything else is a decision: answer with one of its "moves", exactly as written.
Run it with   ./scoundrel try "cmd:node my_bot.js"

For its rating, a bot also says how much it thought: how many ways to play a room it tried in
its head since its last answer. plans() counts them for you. If you try rooms in a way of your
own, call think(). In another language, add it to the answer: "KS with weapon # 57".
"""
import json
import sys
from collections import namedtuple

FRESH = 99   # weapon_last of a weapon that hasn't killed anything
VALUES = {**{str(n): n for n in range(2, 11)}, "J": 11, "Q": 12, "K": 13, "A": 14}

Table = namedtuple("Table", "health max_health weapon weapon_last room room_number taken just_skipped unseen bottom moves")
Plan = namedtuple("Plan", "moves health weapon weapon_last left skip wins")


_thoughts = 0


def think(n=1):
    global _thoughts
    _thoughts += n


def value(card): return VALUES[card[:-1]]
def is_monster(card): return card[-1] in "CS"
def is_weapon(card): return card[-1] == "D"
def is_potion(card): return card[-1] == "H"


def plans(table):
    """Every way to play this room that you survive, and skipping it if that's allowed."""
    room, need = table.room, min(3, len(table.room))
    if "skip" in table.moves:
        yield Plan(("skip",), table.health, table.weapon, table.weapon_last, None, True, False)
    last_room = not table.unseen and not table.bottom

    def go(cards, moves, health, weapon, last, drank):
        if len(moves) == need:
            think()
            left = cards[0] if cards else None
            yield Plan(moves, health, weapon, last, left, False, last_room and not cards)
            return
        for i, card in enumerate(cards):
            rest, v = cards[:i] + cards[i + 1:], value(card)
            if is_weapon(card):
                yield from go(rest, moves + (card,), health, v, FRESH, drank)
            elif is_potion(card):
                healed = health if drank else min(table.max_health, health + v)
                yield from go(rest, moves + (card,), healed, weapon, last, True)
            else:
                if health > v:
                    yield from go(rest, moves + (card,), health - v, weapon, last, drank)
                hit = max(0, v - weapon)
                if weapon and v < last and health > hit:
                    yield from go(rest, moves + (card + " with weapon",), health - hit, weapon, v, drank)

    yield from go(tuple(room), (), table.health, table.weapon, table.weapon_last, False)


def play_moves(choose, new_game=lambda: None):
    global _thoughts
    answers, sys.stdout = sys.stdout, sys.stderr   # so a print() in your bot doesn't reach the simulator
    for line in sys.stdin:
        d = json.loads(line)
        if d.get("new"):
            new_game()
            continue
        table = Table(d["health"], d["maxHealth"], d["weapon"], d["weaponLast"] or FRESH, d["room"], d["roomNumber"],
                      d["taken"], d["justSkipped"], d["unseen"], d["bottom"], d["moves"])
        move = choose(table)
        print(move, "#", _thoughts, file=answers, flush=True)
        _thoughts = 0


def play_rooms(score):
    todo = []

    def new_game():
        todo.clear()

    def choose(table):
        if not todo:
            # finishing the dungeon always comes first, with as much health as possible
            best = max(plans(table), key=lambda p: (p.wins, p.health if p.wins else score(table, p)), default=None)
            todo.extend(best.moves if best else table.moves[:1])   # no plan = every one is deadly
        return todo.pop(0)

    play_moves(choose, new_game)
