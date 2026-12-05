-- Name: Companion Dashboard
-- Auto-cycling living hub: Munich Clock (CET/CEST), Weather, MVG Transit & Bundesliga Matchday.
local STOP_ID="de:09162:8"
local STOP_NAME="DONNERSBERGERBR."
local TEAM_ID=87
local PAGE_MS=20000
local WX_URL="https://api.open-meteo.com/v1/forecast?latitude=48.137&longitude=11.575&current=temperature_2m,weather_code,is_day&timezone=auto"
local MVG_URL="https://www.mvg.de/api/bgw-pt/v3/departures?globalId="..STOP_ID.."&limit=10&transportTypes=BUS,SBAHN"
local BL_BASE="https://api.openligadb.de/getmatchdata/bl1"
local blUrl=BL_BASE
local sin,cos,abs,pi=math.sin,math.cos,math.abs,math.pi
local function round(n) return math.floor(n+0.5) end
local function ascii(s) return (tostring(s or ""):gsub("ä","ae"):gsub("ö","oe"):gsub("ü","ue"):gsub("Ä","Ae"):gsub("Ö","Oe"):gsub("Ü","Ue"):gsub("ß","ss")) end
local function daysOf(y,m,d)
  if m<=2 then y,m=y-1,m+12 end
  return 365*y+y//4-y//100+y//400+(153*m-457)//5+d-719469
end
local function toLocal(y,m,d,h,mi)
  local cest=m>3 and m<10
  if m==3 or m==10 then
    local ls=31-((daysOf(y,m,31)+4)%7)
    cest=m==3 and (d>ls or (d==ls and h>=1)) or (d<ls or (d==ls and h<1))
  end
  h=h+(cest and 2 or 1)
  if h>=24 then
    local lp=y%4==0 and (y%100~=0 or y%400==0)
    local md=({31,lp and 29 or 28,31,30,31,30,31,31,30,31,30,31})[m]
    h,d=h-24,d+1; if d>md then d,m=1,m+1; if m>12 then m,y=1,y+1 end end
  end
  return y,m,d,h,mi,cest and "CEST" or "CET"
end
local function utcMin(y,m,d,h,mi) return daysOf(y,m,d)*1440+h*60+mi end
local function parseIso(s)
  local y,m,d,h,mi=(s or ""):match("^(%d%d%d%d)%-(%d%d)%-(%d%d)T(%d%d):(%d%d)")
  return y and utcMin(tonumber(y),tonumber(m),tonumber(d),tonumber(h),tonumber(mi)) or nil
end
local pet=hub.avatar.load()
local PAGES={"clock","weather","transit","match"}
local pageIdx,ticks,pageMs,holdMs,petTimer=1,0,0,0,0
local req,reqKind,wxAge,mvgAge,blAge=nil,nil,300000,45000,60000
local wx,deps,depIdx,depMs,match,matchToday=nil,{},1,0,nil,false
local HEART={"01010","11111","11111","01110","00100"}
local app={interval=pet and pet.interval or 100}

local function depMins(d)
  local c=hub.clock()
  local now=daysOf(c.year,c.month,c.day)*86400+c.hour*3600+c.minute*60+(c.second or 0)
  return math.max(0,math.floor((((d.realtime and d.rtMs) or d.planMs or 0)//1000-now+30)/60))
end
local function matchPhase(m)
  if not m then return "NO MATCH","next" end
  if m.done then return "FINAL","finished" end
  local c=hub.clock()
  local d=m.kick and (utcMin(c.year,c.month,c.day,c.hour,c.minute)-m.kick) or nil
  if not d then return "SCHEDULED","next" end
  if d<0 then
    local y,mo,dy,h,mi=m.date:match("^(%d%d%d%d)%-(%d%d)%-(%d%d)T(%d%d):(%d%d)")
    if y then local _,lm,ld,lh,lmi,tz=toLocal(tonumber(y),tonumber(mo),tonumber(dy),tonumber(h),tonumber(mi))
      return string.format("%02d-%02d %02d:%02d %s",lm,ld,lh,lmi,tz),"next" end
    return "UPCOMING","next"
  end
  if d<=150 then return d<45 and ("~"..d.."' LIVE") or d<60 and "~HT LIVE" or d<105 and ("~"..(d-15).."' LIVE") or "~90+' LIVE","live" end
  return "FINAL","finished"
end
local function syncPageMood()
  if not (pet and pet.set_mood) then return end
  if petTimer>0 then pet.set_mood("cheer","<3 Happy desk!"); return end
  local pg=PAGES[pageIdx]
  if pg=="clock" then
    local c=hub.clock(); local _,_,_,h=toLocal(c.year,c.month,c.day,c.hour,c.minute)
    pet.set_mood((h>=22 or h<6) and "sleep" or "idle")
  elseif pg=="weather" then
    local k=wx and wx.kind or "cloud"
    pet.set_mood(k=="rain" and "rain" or k=="snow" and "cheer" or k=="night" and "sleep" or "idle")
  elseif pg=="transit" then
    local d=deps[depIdx]; local m=d and depMins(d) or 9
    if d and m<=2 then pet.set_mood("alert","RUN!! Leaving now!!")
    elseif d and m<=5 then pet.set_mood("hurry","Time to head out!")
    elseif d and d.delay>=5 then pet.set_mood("rain","+"..d.delay.."m delay... MVG!")
    else pet.set_mood("idle") end
  else
    local _,ph=matchPhase(match)
    if ph=="live" then pet.set_mood("hurry")
    elseif ph=="finished" and match then
      local fav=match.id1==TEAM_ID and match.s1 or match.id2==TEAM_ID and match.s2
      local opp=match.id1==TEAM_ID and match.s2 or match.id2==TEAM_ID and match.s1
      if fav and opp and fav>opp then pet.set_mood("cheer","Full time victory!!")
      elseif fav and opp and fav<opp then pet.set_mood("rain","Tough loss...")
      else pet.set_mood("sleep","Full time!") end
    else pet.set_mood("idle") end
  end
end
local function parseWx(body)
  local d=hub.http.json_decode(body,true)
  if type(d)~="table" or type(d.current)~="table" then return end
  local cur=d.current; local temp,code,day=tonumber(cur.temperature_2m),tonumber(cur.weather_code) or 0,tonumber(cur.is_day)
  if not temp then return end
  local k,l="cloud","CLOUDY"
  if day==0 then k,l="night","CLEAR"
  elseif (code>=71 and code<=77) or code==85 or code==86 then k,l="snow","SNOW"
  elseif (code>=51 and code<=67) or (code>=80 and code<=82) or code>=95 then k,l="rain","RAIN"
  elseif code<=1 then k,l="sun","SUNNY" end
  wx={temp=round(temp),kind=k,label=l}; if PAGES[pageIdx]=="weather" then syncPageMood() end
end
local function parseMvg(body)
  local list=hub.http.json_decode(body,true); if type(list)~="table" then return end
  local out={}
  for _,it in ipairs(list) do
    if not it.cancelled and it.label and it.destination then
      out[#out+1]={kind=it.transportType=="SBAHN" and "SBAHN" or "BUS",label=ascii(it.label),dest=ascii(it.destination),
        realtime=it.realtime==true,delay=tonumber(it.delayInMinutes) or 0,
        planMs=tonumber(it.plannedDepartureTime),rtMs=tonumber(it.realtimeDepartureTime)}
      if #out>=6 then break end
    end
  end
  if #out>0 then deps=out; if depIdx>#deps then depIdx=1 end end
  if PAGES[pageIdx]=="transit" then syncPageMood() end
end
local function parseBl(body)
  local list=hub.http.json_decode(body,true); if type(list)~="table" or #list==0 then return end
  if blUrl==BL_BASE and list[1].leagueSeason and list[1].group and list[1].group.groupOrderID then
    blUrl=BL_BASE.."/"..list[1].leagueSeason.."/"..list[1].group.groupOrderID; blAge=60000; return
  end
  local c=hub.clock(); local nowMin=utcMin(c.year,c.month,c.day,c.hour,c.minute); local pick=nil
  for _,m in ipairs(list) do
    if m.team1 and m.team2 then
      local kick=parseIso(m.matchDateTimeUTC)
      local live=not m.matchIsFinished and kick and nowMin>=kick and (nowMin-kick)<=150
      local isFav=m.team1.teamId==TEAM_ID or m.team2.teamId==TEAM_ID
      if isFav or (live and not pick) or not pick then
        local best; for _,r in ipairs(m.matchResults or {}) do if not best or (r.resultOrderID or 0)>(best.resultOrderID or 0) then best=r end end
        local s1,s2=best and best.pointsTeam1,best and best.pointsTeam2
        local last=m.goals and m.goals[#m.goals]
        if not m.matchIsFinished and last and last.scoreTeam1~=nil then s1,s2=last.scoreTeam1,last.scoreTeam2 end
        pick={id1=m.team1.teamId,id2=m.team2.teamId,
          t1=ascii(m.team1.shortName~="" and m.team1.shortName or m.team1.teamName),
          t2=ascii(m.team2.shortName~="" and m.team2.shortName or m.team2.teamName),
          s1=s1,s2=s2,done=m.matchIsFinished,date=m.matchDateTimeUTC,kick=kick}
        if isFav then break end
      end
    end
  end
  match=pick; matchToday=pick~=nil and pick.kick~=nil and abs(nowMin-pick.kick)<=720
  if PAGES[pageIdx]=="match" then syncPageMood() end
end
local function pumpHttp()
  if not (hub.http and hub.http.get) then return end
  if req then
    local r=hub.http.poll(req)
    if r then local k=reqKind; req,reqKind=nil,nil
      if r.status==200 and r.body then if k=="wx" then parseWx(r.body) elseif k=="mvg" then parseMvg(r.body) elseif k=="bl" then parseBl(r.body) end end
    end; return
  end
  if mvgAge>=45000 then local id=hub.http.get(MVG_URL); if id then req,reqKind,mvgAge=id,"mvg",0 end
  elseif wxAge>=300000 then local id=hub.http.get(WX_URL); if id then req,reqKind,wxAge=id,"wx",0 end
  elseif blAge>=60000 then local id=hub.http.get(blUrl); if id then req,reqKind,blAge=id,"bl",0 end end
end
local function stepPage(delta,manual)
  for _=1,#PAGES do pageIdx=(pageIdx-1+delta)%#PAGES+1; if manual or PAGES[pageIdx]~="match" or matchToday then break end end
  pageMs=0; if manual then holdMs=30000 end; syncPageMood()
end
syncPageMood()

local function update(e)
  if e=="left" then stepPage(-1,true); return
  elseif e=="right" then stepPage(1,true); return
  elseif e=="select" then
    petTimer=18
    if PAGES[pageIdx]=="transit" then mvgAge=45000 elseif PAGES[pageIdx]=="weather" then wxAge=300000 elseif PAGES[pageIdx]=="match" then blAge=60000 end
    syncPageMood(); return
  elseif e~="tick" then return end
  local dt=app.interval or 100
  ticks=ticks+1; pageMs,wxAge,mvgAge,blAge=pageMs+dt,wxAge+dt,mvgAge+dt,blAge+dt
  if holdMs>0 then holdMs=math.max(0,holdMs-dt) end
  if petTimer>0 then petTimer=petTimer-1; if petTimer==0 then syncPageMood() end end
  if PAGES[pageIdx]=="transit" and #deps>1 then depMs=depMs+dt; if depMs>=5000 then depMs=0; depIdx=depIdx%#deps+1; syncPageMood() end end
  if holdMs==0 and pageMs>=PAGE_MS then stepPage(1,false) end
  pumpHttp()
  local pg,c=PAGES[pageIdx],hub.clock(); local _,_,_,lh=toLocal(c.year,c.month,c.day,c.hour,c.minute)
  local night,noProps,ambient,fx=lh>=22 or lh<6,false,false,nil
  if pg=="clock" then ambient=(petTimer==0); fx=night and 70 or nil
  elseif pg=="weather" then local k=wx and wx.kind or "cloud"; ambient=(petTimer==0 and (k=="night" or k=="cloud" or k=="sun")); fx=(k=="snow" or k=="night") and 70 or nil
  elseif pg=="transit" then local d=deps[depIdx]; local m=d and depMins(d) or 9; ambient=(petTimer==0 and m>5 and not (d and d.delay>=5)); fx=m<=2 and 74 or m<=5 and 68 or 60
  else noProps=true; local _,ph=matchPhase(match); ambient=(ph~="live" and petTimer==0); fx=ph=="live" and (50+sin(ticks*0.07)*24) or 50 end
  if pet then pet.step("tick",{embedded=true,no_props=noProps,ambient=ambient,focus_x=fx}) end
  app.interval=(not req and petTimer==0 and ((pg=="clock" and night) or (pg=="weather" and wx and wx.kind=="night"))) and 600 or (pet and pet.interval or 100)
end

local function view()
  local cols,scale=100,4; local rows=math.min(73,(hub.height-20)//scale); local ground,g=rows-2,{}
  for i=1,rows do g[i]=string.rep("0",cols) end
  local function span(y,a,b,ink)
    y,a,b=round(y),math.max(1,round(a)),math.min(cols,round(b))
    if g[y] and a<=b then g[y]=g[y]:sub(1,a-1)..string.rep(ink or "1",b-a+1)..g[y]:sub(b+1) end
  end
  local function rect(x1,y1,x2,y2,ink) for y=round(y1),round(y2) do span(y,x1,x2,ink) end end
  local function oval(cx,cy,rx,ry,ink)
    for y=math.ceil(cy-ry),math.floor(cy+ry) do local dx=rx*math.sqrt(math.max(0,1-((y-cy)/ry)^2)); span(y,cx-dx,cx+dx,ink) end
  end
  local pg,title,sub,extra,pill=PAGES[pageIdx],"","","","CLOCK"
  local noProps=pg=="match"; span(ground,1,cols)
  if pg=="clock" then
    local c=hub.clock(); local ly,lm,ld,lh,lmi,tz=toLocal(c.year,c.month,c.day,c.hour,c.minute); local night=lh>=22 or lh<6
    if night then oval(86,12,4.5,4.5); oval(88.2,11,4,4,"0")
    else oval(86,12,4,4); for i=0,7 do local a=i*pi/4+ticks*0.03; span(12+sin(a)*7,86+cos(a)*7,86+cos(a)*7) end end
    local lx=93; span(ground-1,lx-3,lx+3); span(ground-2,lx-2,lx+2); for y=ground-11,ground-3 do span(y,lx+1,lx+1) end
    span(ground-13,lx-4,lx); span(ground-12,lx-5,lx-1); span(ground-11,lx-6,lx-1); span(ground-10,lx-6,lx-2)
    if night then for dy=1,8 do if (dy+ticks)%2==0 then span(ground-10+dy,lx-4-dy,lx-4-dy) end end end
    title,sub=string.format("%02d:%02d",lh,lmi),string.format("%04d-%02d-%02d %s",ly,lm,ld,tz)
  elseif pg=="weather" then
    pill="WX"; local k,px=wx and wx.kind or "cloud",91
    if k=="rain" then
      for _,cx in ipairs({60,84}) do oval(cx-5,11,5,3); oval(cx+5,11,5,3); oval(cx,9,6,3.8) end
      for i=1,10 do local rx=(i*19+ticks*2)%90+5; span(15+(ticks*2+i*7)%math.max(1,ground-17),rx,rx) end
    elseif k=="snow" then
      for i=1,12 do local sx=(i*17+round(sin(ticks*0.08+i)*4))%92+4; span(13+(ticks+i*5)%math.max(1,ground-15),sx,sx) end
      oval(px,ground-4,4.5,3.8); oval(px,ground-4,3,2.4,"0"); oval(px,ground-10,3.2,2.8); oval(px,ground-10,2,1.6,"0")
      span(ground-13,px-3,px+3); span(ground-14,px-2,px+2)
    elseif k=="sun" then oval(84,13,5,5) else oval(76,12,7,3.8); oval(82,13,5,3) end
    title,sub=wx and (wx.temp.." C  "..wx.label) or "MUNICH WX","MUNICH"
  elseif pg=="transit" then
    pill="MVG"; local sx,deckY=93,15
    rect(sx,ground-16,sx+1,ground-1); oval(sx+0.5,ground-20,4.4,4.4); oval(sx+0.5,ground-20,3,3,"0")
    rect(sx-1,ground-22,sx-1,ground-18); rect(sx+2,ground-22,sx+2,ground-18); span(ground-20,sx-1,sx+2)
    span(deckY,72,99); span(deckY+1,74,75); span(deckY+1,95,96)
    local d=deps[depIdx]; local mins=d and depMins(d) or 9; local vx=74+(ticks//(mins<=2 and 1 or 2))%14
    if d and d.kind=="SBAHN" then rect(vx,deckY-5,vx+15,deckY-1); for wx2=2,11,3 do rect(vx+wx2,deckY-4,vx+wx2+1,deckY-3,"0") end
    else rect(vx,deckY-6,vx+13,deckY-2); for wx2=2,10,3 do rect(vx+wx2,deckY-5,vx+wx2+1,deckY-4,"0") end; oval(vx+3,deckY-1,1.3,1.3); oval(vx+10,deckY-1,1.3,1.3) end
    if d then
      local dest=#d.dest>15 and (d.dest:sub(1,14)..".") or d.dest
      title=(d.kind=="SBAHN" and d.label or ("BUS "..d.label)).."  "..dest
      sub=string.format("In %d min  %s%s",mins,d.realtime and "LIVE" or "SCHED",d.delay>0 and (" +"..d.delay) or "")
      if #deps>1 then local nd=deps[depIdx%#deps+1]; extra="Next: "..nd.label.." "..depMins(nd).."m" end
    else title,sub=STOP_NAME,"Loading MVG..." end
  else
    pill="BL1"; for x=2,cols-1,5 do span(ground+1,x,x+1) end
    local gtop,NET=ground-17,{"101010101010","010010010010","001001001001"}
    for y=gtop+1,ground-1 do
      local frac=(y-gtop)/17; local bl,br,pat=math.max(1,round(5-frac*4)),math.min(cols,round(96+frac*4)),NET[((y-gtop)%3)+1]
      local sl,sr="1"..pat:sub(1,math.max(0,10-bl)).."11","11"..pat:sub(1,math.max(0,br-91)).."1"
      g[y]=g[y]:sub(1,bl-1)..sl..g[y]:sub(bl+#sl,88)..sr..g[y]:sub(89+#sr)
    end
    span(gtop,5,12); span(gtop+1,5,12); span(gtop,89,96); span(gtop+1,89,96)
    local st,ph=matchPhase(match); local bx=ph=="live" and (50+sin(ticks*0.07)*24) or 50
    local by=ground-3.5-(ph=="live" and abs(sin(ticks*0.25))*5 or 0)
    oval(bx,by,3.2,3.2); oval(bx,by,2.0,2.0,"0"); oval(bx,by,0.9,0.9)
    title,sub=match and (match.t1.." "..(match.s1 or "-")..":"..(match.s2 or "-").." "..match.t2) or "BUNDESLIGA",st
  end
  if pet and pet.draw_into then pet.draw_into(g,{cols=cols,ground=ground,no_floor=true,no_sky=true,no_props=noProps}) end
  if petTimer>0 then
    local ax=(pet and pet.anchor and pet.anchor().x) or 50
    local py,px=math.max(13,round(ground-26-(18-petTimer)*0.7)),round(ax-2+sin(petTimer*0.5)*3)
    for i,line in ipairs(HEART) do for j=1,#line do if line:sub(j,j)=="1" then span(py+i-1,px+j-1,px+j-1) end end end
  end
  local w={{type="grid",x=0,y=0,cols=cols,rows=rows,scale=scale,cells=table.concat(g)},
    {text=title,x=8,y=4,scale=2,width=310},{text=sub,x=8,y=24,width=310},
    {type="rect",x=hub.width-62,y=4,width=54,height=18},{text=pill,x=hub.width-62,y=6,width=54,align="center",inverse=1},
    {text=(pet and pet.caption and pet.caption()) or "",x=8,y=hub.height-16,width=hub.width-16,align="center"}}
  if extra~="" then w[#w+1]={text=extra,x=8,y=39,width=276} end
  return w
end
app.render=function(e) update(e); return view() end
return app
