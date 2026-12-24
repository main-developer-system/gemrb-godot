"""Writes the step files that start from the loaded party next to the duergar."""
load=[x for x in open('steps/load.txt').read().split('\n') if x and not x.startswith('check')]
start=load+['ctl GUILOAD 0 27','move 640 300','wait 2300','move 660 320','wait 300']
there=start+['key 109','wait 600','down 800 380 1','wait 80','up 800 380 1','wait 400','key 27','wait 400','move 760 380','wait 200','ctrl j','wait 1500']
def watch(n,ms=900): return ['wait %d'%ms,'describe']*n
def write(name,steps): open('steps/%s.txt'%name,'w').write('\n'.join(steps)+'\n')
C=lambda w,c: ['ctl GUIW10 %d %d'%(w,c),'wait 300']
write('attack',there+C(1,3)+['check a_sel','act duergar1 0','wait 200','check b_hover','act duergar1']+watch(22)+['check z'])
write('cast',there+C(1,0)+['check a_aerie']+C(3,2)+['check b_third']+C(3,3)+['check c_fourth']+C(3,1)+['check d_pick','act duergar1 0','wait 200','check e_aim','act duergar1']+watch(10)+['check f_after'])
write('shop1',start+['do GiveGoldForce(5000)','wait 1200','do StartStore("INN2616",Myself)','wait 2500','check a_inn'])
write('shop2',start+['do GiveGoldForce(5000)','wait 1200','do StartStore("TEMPLE",Myself)','wait 2500','check a_temple'])
S=lambda w,c,ms=300: ['ctl GUISTORE %d %d'%(w,c),'wait %d'%ms]
inn=start+['do GiveGoldForce(5000)','wait 1000','do StartStore("INN2616",Myself)','wait 2000']
write('shop1',inn+S(3,1)+['check t1']+S(3,2)+['check t2']+S(3,3)+['check t3']+S(3,4)+['check t4']+S(3,1)+S(7,0)+['check r0']+S(7,11,600)+['check r_ask']+S(11,0,4000)+['check r_after'])
write('shop2',start+['do GiveGoldForce(5000)','wait 1000','do StartStore("TEMPLE",Myself)','wait 2000']+S(3,1)+['check t1']+S(3,2)+['check t2']+S(3,3)+['check t3']+S(3,4)+['check t4'])
write('shop3',start+['do GiveGoldForce(5000)','wait 1000','do StartStore("RIBALD",Myself)','wait 2000','check a']+S(3,1)+['check t1']+S(3,2)+['check t2']+S(3,3)+['check t3']+S(3,4)+['check t4'])
write('rent',inn+S(7,0)+S(7,11,600)+['check ask1','move 900 700','wait 700','check ask2','move 640 465','wait 400','check ask3']+S(11,1,700)+['check cancelled']+S(7,11,600)+S(11,0,18000)+['check rested'])
rib=start+['do GiveGoldForce(5000)','wait 1000','do StartStore("RIBALD",Myself)','wait 2000']+S(3,1)
write('buy',rib+S(2,5)+['check pick']+S(2,2,600)+['check bought']+S(2,13)+['check pick2']+S(2,3,600)+['check sold']+S(2,5)+S(2,6)+S(2,7)+['check pick3']+S(2,2,600)+['check bought3'])
write('talk',start+['do StartDialogueNoSet([PC])','wait 1500','check none','do ActionOverride("Yoshimo",StartDialogueNoSet(Player1))','wait 2500','check y1'])
D=lambda n: ['ctl MSGWIN 1 1']
write('talk',start+['do ActionOverride("Yoshimo",JumpToPoint([2230.1330]))','wait 1500','do ActionOverride("Yoshimo",StartDialogueNoSet(Player1))','wait 2500','check y1','key 49','wait 1200','check y2','key 49','wait 1200','check y3','key 49','wait 1200','check y4','key 49','wait 1200','check y5'])

K=lambda k,ms=500: ['key %d'%k,'wait %d'%ms]
SP=lambda t: 'do %s'%t
# a wizard spell learned and memorized by the leader, cast through the action bar
write('spell',there+C(1,1)+['check a_mage']+C(3,2)+['check b_bar']+C(3,5)+['check c_book']+C(3,1)+['check d_picked','act duergar1 0','wait 300','check e_aim','act duergar1']+watch(8)+['check f'])
# formations, right click, tooltips, select all, wheel, map tooltip
write('misc',start+C(3,8)+['check form1','move 700 400','down 700 400 3','wait 300','check rpress','move 740 440','wait 300','check rdrag','up 740 440 3','wait 1500','check rmoved','ctl GUIW10 3 8 3','wait 400','check formmenu','move 30 50','wait 1600','check tip1','move 1240 60','wait 1600','check tip2','key 9','wait 300','check tab'])
def cast(name,res,target='"duergar1"',shots=(500,300,300,500,1200)):
    st=there+['do ReallyForceSpell(%s,%s)'%(target,res)]
    for i,ms in enumerate(shots): st+=['wait %d'%ms,'check s%d'%i]
    write(name,st)
cast('sp_fire','2304'); cast('sp_missile','2112'); cast('sp_web','2215'); cast('sp_bless','1101','Myself')
I=lambda w,c,b='',ms=350: ['ctl GUIINV %d %d %s'%(w,c,b),'wait %d'%ms]
P=['do GiveItemCreate("SW1H01",Myself,1,0,0)','wait 700','do GiveItemCreate("POTN08",Myself,3,0,0)','wait 900','do GiveItemCreate("LEAT01",Myself,1,0,0)','wait 900']
write('inv',start+C(1,0)+P+['key 105','wait 900','check open','ctl GUIINV 2 11','wait 400','check i11','ctl GUIINV 2 12','wait 400','check i12','ctl GUIINV 2 13','wait 400','check i13','ctl GUIINV 2 12 3','wait 700','check info','key 27','wait 400','check back'])
write('jour',start+['do AddJournalEntry(7175,QUEST)','wait 900','key 106','wait 900','check open','key 27','wait 500','check closed'])
M=lambda x,y,ms=300: ['move %d %d'%(x,y),'wait %d'%ms]
B=lambda x,y,b=1: ['down %d %d %d'%(x,y,b),'wait 80','up %d %d %d'%(x,y,b)]
write('door',start+C(1,0)+M(802,397)+['check hover']+B(802,397)+['wait 3500','check opened']+M(804,504)+['check chover']+B(804,504)+['wait 4000','check cont','ctl GUIW10 8 0','wait 500','check take','key 27','wait 600','check done'])
write('cont',start+C(1,0)+M(790,520)+['ctrl j','wait 1800']+M(804,504)+['check chover']+B(804,504)+['wait 3500','check cont','describe'])
write('cont',start+C(1,0)+M(790,520)+['ctrl j','wait 1800']+M(600,332)+['check chover']+B(600,332)+['wait 3500','check cont','ctl GUIW10 8 0','wait 700','check take','ctl GUIW10 8 50','wait 700','check done'])
