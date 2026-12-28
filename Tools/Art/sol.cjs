// Sol's crimson horsehair, fluted steel visor and brass hinge. Use the same
// drawing in the HUD, at launch and in the Dock. Small sizes get fewer cuts.
module.exports=function helmet(small=false) {
 const navy='#0a1235'
 const gradient=(id,stops,x2=0,y2=1,x1=0)=>'<linearGradient id="'+id+'" x1="'+x1+'" y1="0" x2="'+x2+'" y2="'+y2+'">'+stops.map(([k,c])=>'<stop offset="'+k+'" stop-color="#'+c+'"/>').join('')+'</linearGradient>'
 const path=(d,fill,stroke='none',width=0)=>'<path fill="'+fill+'" stroke="'+stroke+'" stroke-width="'+width+'" d="'+d+'"/>'
 const cuts=(d,color,width)=>path(d,'none',color,width)
 const star=(x,y,r)=>'<g transform="translate('+x+' '+y+') scale('+r+')">'+path('M0 -1Q.09 -.14 .8 0Q.12 .1 0 1Q-.1 .09 -.8 0Q-.13 -.12 0 -1Z','#fffee6',navy,.098)+'</g>'
 const coin=(x,y,r,c,stroke='none',w=0)=>'<circle cx="'+x+'" cy="'+y+'" r="'+r+'" fill="'+c+'" stroke="'+stroke+'" stroke-width="'+w+'"/>'
 let art='<defs>'+
 gradient('brass',[[0,'fffee2'],[.26,'ffdf6e'],[.6,'ffb52e'],[1,'b05419']],.28)+
 gradient('crest',[[.02,'ff8174'],[.31,'ff3451'],[.7,'da1044'],[1,'780c42']],.04)+
 gradient('steel',[[0,'ffffff'],[.34,'c7f5ff'],[.65,'7d9fcd'],[1,'38477c']],.14,1,.38)+
 gradient('side',[[0,'edfaff'],[.19,'b7e3f9'],[.58,'718fbd'],[1,'43568b']],.11)+
 gradient('facet',[[0,'c9edff'],[.52,'f6ffff'],[.96,'5d84bf']],.14,.97,.35)+
 '</defs><g stroke-linejoin="round" stroke-linecap="round">'
 // Wind-blown plume curves away behind the helmet.
 art+=path('M484 301C360 171 220 339 40 153Q112 162 143 146Q110 136 93 83C266 167 336 -49 531 67C588 103 623 158 614 264Z','url(#crest)',navy,26)+
 path('M119 179C306 202 340 28 514 128C377 93 276 283 119 179Z','#ff4a54')+
 path('M179 127C297 123 377 -12 525 85C387 32 342 162 179 127Z','#ffad89')+
 path('M244 219Q397 202 460 130Q443 158 423 173Q491 147 521 129Q523 173 506 224Q382 202 244 219Z','#ab0c46')+
 path('M427 274L443 196Q509 156 618 190L623 260Z','url(#brass)',navy,19)
 // Elliptic dome with a split reflection and raised brass ridge.
 art+=path('M191 603Q150 300 415 230C678 154 857 297 879 491L830 750L661 910L284 795Z','url(#steel)',navy,28)+
 path('M220 506Q213 264 526 222Q299 342 308 564Z','#637bb1')+
 path('M371 384Q426 250 660 253Q780 275 831 408Q748 331 679 359L495 423L410 440Z','#fff')+
 path('M589 220Q749 247 750 423L712 423Q728 283 589 220Z','url(#brass)',navy,10)+
 path('M200 534L374 505L865 427L815 804L653 935L238 731Z',navy)
 // Slanted eye opening under the visor. Deep shadow behind the lower plate.
 art+=path('M362 555L403 763L655 915L872 737L896 501L729 565Z','#0f2043',navy,29)+
 path('M457 559L726 568L871 497L843 552L742 608L558 597Z','#35bcee')+
 path('M507 561L741 575L840 526L827 549L731 591L586 580Z','#dbfcff')+
 path('M347 559L407 796L696 954L870 807L899 565L746 634Q539 623 347 559Z','url(#side)',navy,29)+
 path('M746 649L886 584L861 798L707 926Z','url(#facet)')+
 path('M368 582Q594 652 746 641L699 917L675 890L683 697Q470 653 368 582Z','#eafaff')+
 path('M413 784L697 927L868 776L861 811L698 954L417 807Z','url(#brass)',navy,11)
 if(!small)art+=cuts('M465 663L478 783M532 690L537 814M605 707L601 841M782 692L762 810M836 654L822 771',navy,23)
 else art+=cuts('M493 680L502 778M606 710L605 834M802 682L785 785',navy,36)
 // Swept visor, collar and circular pivot.
 art+=path('M321 529Q547 470 725 314L923 474L737 574Q562 568 321 529Z','url(#facet)',navy,25)+
 path('M727 332L902 473L740 551Z','url(#steel)')+
 path('M401 525L736 539L917 463L921 484L738 576Q563 568 360 540Z','url(#brass)',navy,8)+
 path('M725 325L753 538L731 553L708 340Z','#ffffff')+
 path('M155 514L336 489L398 795L198 723L225 655Z','url(#side)',navy,22)+
 path('M184 534L281 527L266 633L234 611Z','#faffff')+
 path('M206 721L401 773L406 814L198 752Z','url(#brass)',navy,15)+
 coin(332,536,85,'url(#brass)',navy,22)+coin(332,536,42,navy)+coin(332,536,26,'#ffefae')
 if(!small)art+=cuts('M526 484L617 443M596 487L664 449',navy,16)+star(199,393,94)+star(873,806,77)
 return art+'</g>'
}
