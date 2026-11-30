# SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
# SPDX-License-Identifier: Apache-2.0
"""Exercise tracker behavior with deterministic OpenLigaDB responses."""

import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LUA = shutil.which('lua')


@unittest.skipUnless(LUA, 'Lua is required for tracker checks')
class BundesligaTests(unittest.TestCase):
    def test_dates_scores_and_single_request(self):
        script = r'''
local calls, polls = 0, 0
local matches = {
 {matchID=1,matchDateTimeUTC="2025-12-31T23:50:00Z",matchIsFinished=false,
  team1={shortName="Köln"},team2={shortName="Düsseldorf"},
  matchResults={{resultOrderID=1,pointsTeam1=1,pointsTeam2=0}},
  goals={{matchMinute=55,scoreTeam1=2,scoreTeam2=1},
         {matchMinute=55,scoreTeam1=2,scoreTeam2=2}}},
 {matchID=2,matchDateTimeUTC="2026-01-01T02:00:00Z",matchIsFinished=false,
  team1={shortName="Future"},team2={shortName="Team"},matchResults={},goals={}},
 {matchID=3,matchDateTimeUTC="2025-12-30T14:30:00Z",matchIsFinished=true,
  team1={shortName="Done"},team2={shortName="Team"},
  matchResults={{resultOrderID=2,pointsTeam1=3,pointsTeam2=2},
                {resultOrderID=1,pointsTeam1=1,pointsTeam2=0}},goals={}},
 {matchID=4,matchDateTimeUTC="2026-01-01T00:00:00Z",matchIsFinished=false,
  team1={shortName="Live Two"},team2={shortName="Team"},matchResults={},goals={}}
}
local clock={year=2025,month=12,day=31,hour=12,minute=0}
hub={height=284,clock=function() return clock end,
 http={get=function(url) calls=calls+1; assert(url:match("/getmatchdata/bl1$")); return calls end,
 poll=function(id) polls=polls+1; return polls==1 and {status=200,body="data"} or {status=500} end,
 json_decode=function(body) assert(body=="data"); return matches end}}
local app=assert(loadfile(arg[1]))()
assert(calls==1, "must request immediately")
app.render("tick")
local future=app.render("right")
assert(future[5].text=="- : -" and future[6].text=="01-01 02:00 UTC", "future game")
clock={year=2026,month=1,day=1,hour=0,minute=10}
for i=1,9 do app.render("tick") end
local live=app.render("tick")
assert(live[5].text=="2 : 2" and live[6].text=="~20'", "live score or date boundary")
assert(live[2].text=="Koeln" and live[3].text=="Duesseldorf", "unsupported umlauts")
local top,bottom,halfway,center=live[7],live[8],live[9],live[10]
assert(center.y+center.radius==(top.y+bottom.y+top.height)/2, "pitch center")
assert(center.x+center.radius==top.x+top.width/2 and
       center.x+center.radius==halfway.x+halfway.width/2, "halfway line")
local home,away=live[11],live[12]
assert(home.x==away.x and home.y+home.radius-top.y==
       bottom.y+bottom.height-(away.y+away.radius), "goal marker symmetry")
local manual=app.render("right")
assert(manual[2].text=="Future", "manual navigation includes upcoming games")
assert(app.render("right")[2].text=="Done", "manual navigation includes finished games")
assert(app.render("left")[2].text=="Future", "manual left navigation")
assert(calls==1, "must not fetch individual matches")
for i=1,9 do assert(app.render("tick")[2].text=="Future", "manual hold") end
assert(app.render("tick")[2].text=="Koeln", "return to live games")
for i=1,3 do app.render("tick") end
local second=app.render("tick")
assert(second[2].text=="Live Two" and second[6].text=="~10'" and
       second[5].text=="- : -", "auto-sweep only live games without inventing a score")
for i=1,4 do live=app.render("tick") end
assert(live[2].text=="Koeln", "auto-sweep wraps live games")
clock={year=2026,month=1,day=1,hour=0,minute=40}
assert(app.render("tick")[6].text=="~HT", "estimated half-time")
clock={year=2026,month=1,day=1,hour=1,minute=10}
assert(app.render("tick")[6].text=="~65'", "estimated second half")
clock={year=2026,month=1,day=2,hour=0,minute=10}
app.render("right")
local finished=app.render("right")
assert(finished[5].text=="3 : 2" and finished[6].text=="END", "final score order")
while calls<2 do app.render("tick") end
assert(calls==2, "refresh after 30 seconds")
local retained=app.render("tick")
assert(#retained>2 and retained[#retained].text=="UPDATE FAILED", "retain data on error")
'''
        subprocess.run(
            [LUA, '-', str(ROOT / 'applications/desk-hub/data/templates/bundesliga.lua')],
            input=script,
            text=True,
            check=True,
            timeout=10,
        )

    def test_fetches_explicit_matchday_for_fresh_scores(self):
        script = r'''
local calls={}
local stale={{leagueSeason=2026,group={groupOrderID=11}}}
local fresh={{matchID=83249,matchDateTimeUTC="2026-11-29T14:30:00Z",
 matchIsFinished=false,team1={shortName="Freiburg"},team2={shortName="Leipzig"},
 matchResults={},goals={{matchMinute=80,scoreTeam1=2,scoreTeam2=2}}}}
hub={height=284,clock=function() return {year=2026,month=11,day=29,hour=16,minute=0} end,
 http={get=function(url) calls[#calls+1]=url; return #calls end,
 poll=function(id) return {status=200,body=id==1 and "stale" or "fresh"} end,
 json_decode=function(body) return body=="stale" and stale or fresh end}}
local app=assert(loadfile(arg[1]))()
app.render("tick")
assert(calls[2]:match("/getmatchdata/bl1/2026/11$"), "explicit matchday request")
local v=app.render("tick")
assert(v[2].text=="Freiburg" and v[5].text=="2 : 2", "fresh score")
assert(#calls==2, "no individual match requests")
'''
        subprocess.run(
            [LUA, '-', str(ROOT / 'applications/desk-hub/data/templates/bundesliga.lua')],
            input=script,
            text=True,
            check=True,
            timeout=10,
        )


if __name__ == '__main__':
    unittest.main()
