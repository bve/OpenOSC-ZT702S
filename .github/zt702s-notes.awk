# OpenOSC's "What's new" without what this port leaves out: other languages, the OpenOSC Recovery, the ZT703S/ZT706S's own
# hardware and what needs a second channel or a clock line (decoders like SMBus or SWD, gain and phase).
function out(s) { if (blank && done) print ""; blank = 0; done = 1; if (head != "") { print head; print ""; head = "" } print s }
/^## What.s new/ { on = 1; next }
/^## |^### Testing/ { on = 0 }
!on { next }
/^### / { sub(/Languages and |and [Ll]anguages/, ""); head = "#" $0; gone = /Recovery|SMBus|SWD|I2C|SPI|MDIO|[Gg]ain and phase|Bode|file loss|[Jj]ournal/; skip = 0; next }
/^[-*] / { skip = ($0 ~ /[Ll]anguage|[Tt]ranslat|[Ww]ording|ZT70[36]S|[Ii]nterleav|[Ss]econd channel|[Bb]oth channels|Bode|SMBus|SWD|I2C|SPI|MDIO|WAV:TONE|Cortex-M7|X-Y|Persian|Arabic|right-to-left|\*\*(Dutch|Slovak|Italian|German|French|Spanish|Portuguese|Polish|Czech|Russian|Ukrainian|Chinese|Japanese|Korean|Turkish|Hungarian|Swedish|Greek|Romanian)\*\*/) }
{ gsub(/,? and \*\*F3\*\* to change the language/, "") } # one language here: no F3 for it
/^$/ { blank = 1; next }
/^[^-* ]/ && /Cortex-M7|SMBus|SWD|WAV:TONE|[Bb]oth channels|[Ii]nterleav/ { next } # a paragraph line about such hardware
/^[^-* ]/ { skip = 0 } # a paragraph after a left-out bullet
{ gsub(/ for either input/, "") } # one input here
!skip && !gone { out($0) }
