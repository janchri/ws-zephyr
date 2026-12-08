-- Name: Ticker
local u = "https://api.openligadb.de/getmatchesbyteamid/87/8/1"
local request, match, message, ticks = nil, nil, "CONNECTING", 0
local function ascii(s)
return (s:gsub("ü", "ue"):gsub("Ü", "Ue"))
end
local team_name=function(t)return ascii(t.shortName and t.shortName~="" and t.shortName or t.teamName)end
local function refresh()
local id, err = hub.http.get(u)
request = id
if not id then message = err end
end
local function decode(body)
local matches = hub.http.json_decode(body)
local time = hub.clock()
local now, latest = time.date .. "T" .. time.time .. "Z", nil
for _, item in ipairs(matches) do
local a, b = item.team1, item.team2
local date = item.matchDateTimeUTC or ""
if a and b and (a.teamId == 87 or b.teamId == 87) and date <= now and
 date > (latest and latest.matchDateTimeUTC or "") then latest = item end
end
match = latest
message = "NO MATCH"
end
local function scorer(m)
local home, away, hname, aname = 0, 0, "", ""
for _, goal in ipairs(m.goals or {}) do
local gh, ga = goal.scoreTeam1 or home, goal.scoreTeam2 or away
if gh > home or ga > away then
  local name = goal.goalGetterName or "Goal"
  if gh > home then hname = name else aname = name end
end
home, away = gh, ga
end
return hname, aname
end
local line=function(x,y,w,h)return{type="rect",x=x,y=y,width=w,height=h,inverse=1}end
local function view()
local home, away = "BORUSSIA", "OPPONENT"
local score_home, score_away, left_goal, right_goal = "-", "-", "", ""
if match then
home, away = team_name(match.team1), team_name(match.team2)
local result
for _, item in ipairs(match.matchResults or {}) do
  if not result or (item.resultOrderID or 0) >= (result.resultOrderID or 0) then result = item end
end
if result then score_home, score_away = tostring(result.pointsTeam1), tostring(result.pointsTeam2)
elseif not match.matchIsFinished then score_home, score_away = "0", "0" end
left_goal, right_goal = scorer(match)
end
local score_scale=(#score_home>1 or #score_away>1) and 2 or 3
local live = match and not match.matchIsFinished
local widgets = {
{text="TICKER",x=12,y=5,scale=2},
{text=home,x=12,y=38,width=180,scale=2},
{text=away,x=208,y=38,width=180,scale=2},
{type="rect",x=12,y=68,width=188,height=130},
{type="rect",x=200,y=68,width=188,height=130},
line(12,68,376,2),line(12,196,376,2),line(12,68,2,130),line(386,68,2,130),
line(199,68,2,130),
line(12,88,48,2),line(12,176,48,2),line(58,88,2,90),
line(12,108,20,2),line(12,156,20,2),line(30,108,2,50),
line(340,88,48,2),line(340,176,48,2),line(340,88,2,90),
line(368,108,20,2),line(368,156,20,2),line(368,108,2,50),
line(50,130,4,4),line(346,130,4,4),
{type="circle",x=166,y=99,radius=34,border_width=3,border_color="white"},
{text=score_home,x=176,y=122,width=20,scale=score_scale,inverse=1,align="center"},
{text=":",x=191,y=122,width=18,scale=score_scale,inverse=1,align="center"},
{text=score_away,x=204,y=122,width=20,scale=score_scale,inverse=1,align="center"},
{text="LAST GOAL",x=12,y=211},
{text=ascii(left_goal),x=12,y=234,width=180,scale=2},
{text=ascii(right_goal),x=208,y=234,width=180,scale=2},
}
if live then
local pulse = 5 + ticks % 5
widgets[#widgets+1] = {type="circle",x=322-pulse,y=18-pulse,radius=pulse,
  border_width=1,border_color="white"}
widgets[#widgets+1] = {type="circle",x=320,y=16,radius=2,border_width=0,
  border_color="white",bg_color="white"}
widgets[#widgets+1] = {text="Live",x=337,y=9,width=50}
else
widgets[#widgets+1] = {text=match and "End" or message,x=337,y=9,width=55}
end
return widgets
end
refresh()
return {
interval=1000,
render=function(event)
ticks = ticks + 1
if request then
  local result, err = hub.http.poll(request)
  if result then
    request = nil
    if result.error then message = "NETWORK ERROR " .. result.error
    elseif result.status == 200 then decode(result.body)
    else message = "HTTP " .. result.status end
  elseif err then request, message = nil, err end
end
if not request and ticks >= 900 then ticks = 0; refresh() end
return view()
end
}
