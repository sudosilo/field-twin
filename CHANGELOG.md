Field Twin changelog

2026-12-31, v2026.12.31. Places from the member portal now show as green pins on the map.

2026-12-28, v2026.12.28. Added Field Boss, a check in and business boss page. It uses the shared login, has its own menu button, and its answers go into the day log.

2026-12-23, v2026.12.23. The server now keeps reconnecting to its data store after a restart. A new watch job checks the live app and opens an issue when it is down.

2026-12-06, v2026.12.06. The Field Twin Companion reads the truck through the OBD port over CAN bus: speed, engine speed, coolant, fuel and odometer where the car offers them, and it counts miles from the car's own speed. The phone app shows the car readings under the FT Companion switch and adds up car miles for each day. The CAN board is on GPIO19 and GPIO20 with power from GPIO18, and the accelerometer moved to GPIO23 and RXD with power from TXD. Speed and road roughness readings use the car's speed and the phone's position when the board has no GPS. The Companion firmware is now at build 15.

2026-12-05, v2026.12.05. The Field Twin Companion firmware moved to build 14. The app now sends standard security headers.

2026-12-04, v2026.12.04. The Field Twin Companion round screen keeps its middle clear for the map: small compass letters on the rim, a small speed readout and a signal icon in the corners, and no status words. It turns dark after sunset and light after sunrise from the clock and your position, the way a car dashboard does. The phone now sends its compass and clock to the companion.

2026-12-03, v2026.12.03. The Field Twin Companion shows directions on its round screen now: distance and the next turn across the top, a heading up map with the route in the middle, speed and miles to go below. The small screen and the board light flash a color for a new turn, notices, arrival, going off route and Field Chat. The round screen moved to the left header pins and the accelerometer to GPIO18 and GPIO19.

2026-12-02, v2026.12.02. The Field Twin Companion drives a round screen as a gauge beside its main screen, with a heading up compass, speed, a pointer to the next turn and a road roughness arc. It reads the LIS3DH accelerometer board, and its GPS works with the two data wires in either order.

2026-11-27, v2026.11.27. Added a ticket clock that logs time on site on the ticket and syncs it. Added a work clock, so every locker visit logs itself with no ticket needed.

2026-11-25, v2026.11.25. Added shared Hub View library tables and a worker schedule. The Hub View worker now runs only when its queue holds jobs.

2026-11-23, v2026.11.23. The route view now follows you up close, the floating window stays on you, and the Sites tab is now called Site survey. The phone app can rotate, dim the screen, and stay awake for the dash cam. Hire Portal got shared tables, admins who join with an owner code, and a cleanup for test applications.

2026-11-21, v2026.11.21. Added a Charging station place type with its own sign and its own form.

2026-11-16, v2026.11.16. Added Tickets. Scan ticket screen reads work tickets from a photo of the work phone, a check screen fixes misreads and picks the locker, and each open ticket shows on the map as a countdown ring. Best next and the fork card rank stops by SLA slack after drive time, and closes inside SLA earn points. The receipt and ticket readers now share one photo reader that falls back through newer models, and Service check shows the reader key and the last reader error.

2026-11-15, v2026.11.15. Added a Sites tab that puts the RTSS and RDSS survey sites on the map, with the surveys, visit log, stops, notes and photos for each place. RTSS and RDSS now open inside Field Twin and share site details. A Field Twin account works in both survey tools, and the survey server records who saved. A color key now drops down, there is a new Dash cam tab, and an RTSS and RDSS switch sits above the surveys.

2026-11-14, v2026.11.14. Field Chat now runs on its own twin chat, apart from Cat Command Chat.

2026-11-13, v2026.11.13b. Each wireless survey now also goes to WiGLE once a WiGLE account is connected on the Field Twin server through WIGLE_API_NAME and WIGLE_API_TOKEN. Only the radio list, time and phone position are sent.

2026-11-13, v2026.11.13. Each locker page now has a Wireless survey. In the phone app, Scan Wi-Fi and Bluetooth lists every Wi-Fi network and Bluetooth device heard at the locker with band, channel and signal strength, sums up how crowded the 2.4 band is, and saves the scan on the locker.

2026-11-12, v2026.11.12. The locker site section now has an oversize module count, so a bank with two tall doors beside one full height door module is passed to Parcelsun the way it stands. Open in Parcelsun now carries the exact bank saved from Parcelsun, slot by slot.

2026-11-11, v2026.11.11. Each locker page now has a Site for Parcelsun section with door count, module count, generation, placement and facing. Aim phone measures which way the front faces with the compass, and Add shade blocker measures a wall or building that shades the locker. Open in Parcelsun opens the heat model with the locker set up and fills blank fields from the latest locker visit survey.

2026-11-10, v2026.11.10. Added one look across the Field Twin apps, so the map, inventory, and roads share a design. Added a night look that follows sunset and sunrise, and a drawn sign for every kind of place.

2026-11-07, v2026.11.07. The odometer check now pulls the newest readings from other phones before it warns. Added a daily miles box that works out miles off the clock by elimination. A leg check compares each leg with the road route and flags side trips.

2026-11-06, v2026.11.06. The Field Twin Companion now draws the streets around you, sent by the phone from OpenStreetMap and refreshed as you drive. The companion shows up more reliably over Bluetooth and can also link over a USB cable. Team lockers shown without signing in now show only the locker, not who shared it or when. Info buttons were brought up to date.

2026-11-03, v2026.11.03. Added the Field Twin Companion, a small dashboard screen that pairs with the phone app over Bluetooth. The phone sends it the route, turns, and lockers, and the companion screen has a browser installer page. An ALL LOCKERS switch shows every team locker as a pin, and the locker list can be read without signing in. Cameras on the map now group into teal count bubbles. A Field Chat room shares members with Cat Command Chat and flashes the map when a message arrives. GO now handles routes around the airport fence.

2026-11-01, v2026.11.01. Added a floating map window. When you leave the app during a route, the map floats with only the next turn showing. Lockers now have names and their own pages, and GO ranks places by arrivals, picks, and logs. Entries and lockers take any number of photos, and the phone app asks for camera permission before any photo button. The place list gained mailbox, casino, parking structure, and diner types.

2026-10-31, v2026.10.31. Added GO navigation. The route banner sits below the tabs with zoom buttons under it, and a Google Maps button hands the destination to Google Maps. The bottom panel now stays above the phone keyboard.

2026-10-29, v2026.10.29. Export, mileage, and search spreadsheets now save into Downloads in the phone app. Added Daily miles, which shows start, end, and business miles for each workday from a start point shared by all phones. Stops can be marked as tickets, and confirmed days lock and save to a spreadsheet. Added a Daily miles report. Added GO, which gives turn by turn routes to a place you say or type, with logged places first.

2026-10-25, v2026.10.25. Added end of day debriefs. A prose debrief is written from the day log, and replies are saved with the log.

2026-10-23, v2026.10.23. Added an X on the odometer lock that puts the reading off for half an hour and pauses nags until then.

2026-10-21, v2026.10.21. Phones now show on the map in their own colors, with a shared home for stops and odometer prompts. The timeline uses half hour blocks, and a stop seen by several phones is kept once. Battery use dropped because GPS turns off while parked. The receipt reader retries through network hiccups.

2026-10-20, v2026.10.20. Added an Android app with auto tracking, automatic stops, GPS miles, and odometer prompts that lock the app. Added a live GPS dot and GPS calibration from odometer readings. One sign in now works across Field Twin Teal, Violet, and Glaucous. The receipt reader finds the account login after the camera.

2026-10-18, v2026.10.18. Saving a receipt now checks for duplicates, and likely duplicates are listed on the Spend page.

2026-10-17, v2026.10.17. Field Twin family links now point at Field Twin Glaucous. The Roads tab uses the same Field map.

2026-10-15, v2026.10.15. Added road hazards for crashes, construction, and fatal crash history, limited to the Las Vegas area. Added a day log, Field map and Inventory tabs, and password sign in. Deletes now carry across phones. The blue location dot refreshes about every five minutes. The menu was regrouped with short names.

2026-10-12, v2026.10.12. Added a road quality and travel heat map and a link to Chassisquiver. Rewrote the info page to cover every feature.

2026-10-07, v2026.10.07. Added log and receipt buttons, a road sign look, a thumb dock, marker clustering, and a grouped menu. Added odometer sampling and a mileage page, entry deleting, and a choice of pin location for receipts. Merged account and profile.

2026-10-06, v2026.10.06. Added sign in and cloud sync. Added a search page with filters, totals, a map view, and spreadsheet export. Every entry now has an edit button and notes, and receipts land on the timeline by printed date. Pins can be moved by tapping the map.

2026-09-29, v2026.09.29. Added receipt capture with a spend summary. The receipt address now overrides the phone location. The reader uses a vision service with an offline fallback, and a service check shows why a fallback happened.

2026-09-14, v2026.09.14. The map now shows whether each camera is online.

2026-09-09, v2026.09.09. First release. Added camera markers with icons and roadway labels on the map.
