Field Twin

Field Twin is a phone friendly field log. It is for a person who drives to job sites and needs to record stops, receipts, and miles.

A map shows entries, traffic cameras, and road hazards. Buttons log miles and receipts, and a receipt reader fills in the entry from a photo. Search, history, spend, and mileage views look things up. Sign in syncs entries across phones. An Android app tracks trips and stops automatically and asks for odometer readings. End of day debriefs summarize the day. Daily miles shows each workday's start, end, and business miles, and GO gives turn by turn routes. Tickets keep a clock of time on site, and every locker visit logs itself. A small companion screen can pair with the phone app over Bluetooth.

Live at field-twin-teal.vercel.app.

This app is checked every morning by Control Troll.

Latest change. 2026-12-06, v2026.12.06. The Field Twin Companion reads the truck through the OBD port over CAN bus: speed, engine speed, coolant, fuel and odometer where the car offers them, and it counts miles from the car's own speed. The phone app shows the car readings under the FT Companion switch and adds up car miles for each day. The CAN board is on GPIO19 and GPIO20 with power from GPIO18, and the accelerometer moved to GPIO23 and RXD with power from TXD. Speed and road roughness readings use the car's speed and the phone's position when the board has no GPS. The Companion firmware is now at build 15.

Full history is in CHANGELOG.md.
