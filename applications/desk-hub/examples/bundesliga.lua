-- Name: Bundesliga
local U="https://api.openligadb.de/getmatchdata/bl1"
local B=U
local G,req,e={},nil,"Loading..."
local p,t,f,z=1,0,0,0
local H=hub.height
local function N(s)
return (s:gsub("ä","ae"):gsub("ö","oe"):gsub("ü","ue"):gsub("ß","ss"))
end
local function M(y,m,d,h,min)
local j=y-1
local a=365*j+j//4-j//100+j//400+d
local L={31,28,31,30,31,30,31,31,30,31,30,31}
for i=1,m-1 do a=a+L[i] end
if m>2 and y%4==0 and (y%100 ~=0 or y%400==0) then a=a+1 end
return a*1440+h*60+min
end
local function K(s)
if not s then return nil end
local y,m,d,h,n=s:match("^(%d%d%d%d)%-(%d%d)%-(%d%d)T(%d%d):(%d%d)")
if not y then return nil end
return M(tonumber(y),tonumber(m),tonumber(d),tonumber(h),tonumber(n))
end
local function decode(s)
local D=hub.http.json_decode(s)
if type(D) ~="table" or #D==0 then e="No matches"; return end
local x=D[1]
if U==B and x.leagueSeason and x.group and x.group.groupOrderID then
U=B.."/"..x.leagueSeason.."/"..x.group.groupOrderID
f=30
return
end
local r={}
for _,m in ipairs(D) do
if m.matchID and m.team1 and m.team2 then
local v
for _,r in ipairs(m.matchResults or {}) do
if not v or (r.resultOrderID or 0)>(v.resultOrderID or 0) then v=r end
end
local gs={}
for _,g in ipairs(m.goals or {}) do
gs[#gs+1]={i=g.matchMinute,a=g.scoreTeam1,b=g.scoreTeam2}
end
r[#r+1]={id=m.matchID,a=m.team1.shortName or m.team1.teamName,
b=m.team2.shortName or m.team2.teamName,date=m.matchDateTimeUTC,
s=K(m.matchDateTimeUTC),d=m.matchIsFinished,
s1=v and v.pointsTeam1,s2=v and v.pointsTeam2,g=gs}
end
end
if #r==0 then e="No matches"; return end
local old=G[p] and G[p].id
G,p,e=r,1,nil
for i,m in ipairs(G) do if m.id==old then p=i; break end end
end
local function get()
local err
req,err=hub.http.get(U)
if not req then e=err or "Request failed" end
end
get()
local function view(m,q,n,k)
local V={}
local function add(t) V[#V+1]=t end
local d=m.s and q-m.s
local st=m.d and "END" or not d and "TIME UNKNOWN"
or d<0 and ((m.date or ""):sub(6,10).." "..(m.date or ""):sub(12,16).." UTC")
or d<=150 and (d<45 and "~"..d.."'" or d<60 and "~HT"
or d<105 and "~"..(d-15).."'" or "~90+'") or "AWAITING RESULT"
local a,b=m.s1,m.s2
local last=m.g[#m.g]
if not m.d and last then a,b=last.a,last.b end
local v=a and b and (a.." : "..b) or "- : -"
add{text="BUNDESLIGA  "..n.."/"..k,x=8,y=4,scale=2}
add{text=N(m.a or "Home"),x=8,y=56,width=184,align="center",scale=2}
add{text=N(m.b or "Away"),x=208,y=56,width=184,align="center",scale=2}
add{type="rect",x=135,y=110,width=130,height=34}
add{text=v,x=135,y=116,width=130,align="center",scale=3,inverse=1}
add{text=st,x=0,y=152,width=400,align="center",scale=2}
add{type="rect",x=24,y=H-72,width=352,height=2}
add{type="rect",x=24,y=H-16,width=352,height=2}
add{type="rect",x=199,y=H-72,width=2,height=58}
add{type="circle",x=186,y=H-57,radius=14}
local j=0
for _,g in ipairs(m.g) do
local u=math.min(90,math.max(0,g.i or 0))
local h=(g.a or j)>j
j=g.a or j
add{type="circle",x=24+math.floor(u*344/90),y=h and H-68 or H-26,
radius=4,bg_color=h and "black" or nil}
end
if e then add{text="UPDATE FAILED",x=8,y=H-86} end
return V
end
return {interval=1000,render=function(event)
t,f=t+1,f+1
if req then
local r,err=hub.http.poll(req)
if r then
req=nil
if r.error then e="Network error "..r.error
elseif r.status ~=200 then e="HTTP "..r.status
else decode(r.body) end
elseif err then req,e=nil,err end
end
if not req and f>=30 then
f=0; z=z+1
if z%60==0 then U=B end
get()
end
if #G==0 then return {{text="BUNDESLIGA",x=20,y=40,scale=3},
{text=e or "Loading...",x=20,y=110}} end
local c=hub.clock()
local q=M(c.year,c.month,c.day,c.hour,c.minute)
local o={}
if event=="left" or event=="right" then t=-10 end
if t>=0 then
for i,m in ipairs(G) do
if not m.d and m.s and q>=m.s and q-m.s<=150 then o[#o+1]=i end
end
end
if #o==0 then for i=1,#G do o[i]=i end end
local n=1
for i,v in ipairs(o) do if v==p then n=i end end
if event=="left" then n=(n-2)%#o+1
elseif event=="right" then n=n%#o+1
elseif t>=4 then n,t=n%#o+1,0 end
p=o[n]
return view(G[p],q,n,#o)
end}
