# OpenOSC's "What's new" without what this port leaves out: other languages, the OpenOSC Recovery and the ZT703S/ZT706S's own hardware.
function out(s) { if (blank && done) print ""; blank = 0; done = 1; if (head != "") { print head; print ""; head = "" } print s }
/^## What.s new/ { on = 1; next }
/^## |^### Testing/ { on = 0 }
!on { next }
/^### / { sub(/Languages and |and [Ll]anguages/, ""); head = "#" $0; gone = /Recovery/; skip = 0; next }
/^[-*] / { skip = ($0 ~ /[Ll]anguage|[Tt]ranslat|[Ww]ording|ZT70[36]S|[Ii]nterleav|[Ss]econd channel|Bode|Persian|Arabic|right-to-left|\*\*(Dutch|Slovak|Italian|German|French|Spanish|Portuguese|Polish|Czech|Russian|Ukrainian|Chinese|Japanese|Korean|Turkish|Hungarian|Swedish|Greek|Romanian)\*\*/) }
{ gsub(/,? and \*\*F3\*\* to change the language/, "") } # one language here: no F3 for it
/^$/ { blank = 1; next }
!skip && !gone { out($0) }
