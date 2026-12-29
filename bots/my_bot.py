"""Your bot, in Python. Change score(), then:   ./scoundrel try bots/my_bot.py

Every way to play the room comes through here, and the one with the highest score is played.
Right now it wins 1 game in 280: it wants health, and dislikes leaving monsters behind.

table: .health .weapon .weapon_last .room .room_number .unseen (cards never seen, in no
       particular order) .bottom (cards skipped earlier, in the order they come back)
plan:  .health .weapon .weapon_last (what it leaves you with), .left (the card left for the
       next room, or None), .skip (True for skipping the room), .moves

Cards are strings such as "10D" and "KS". value("KS") is 13, and is_monster("KS") is True.
A weapon that hasn't killed anything yet has weapon_last 99.
"""
from scoundrel import is_monster, play_rooms, value


def score(table, plan):
    if plan.skip:
        return -1000   # skip only when everything else is deadly
    s = plan.health
    if plan.left and is_monster(plan.left):
        s -= value(plan.left)
    return s


play_rooms(score)
