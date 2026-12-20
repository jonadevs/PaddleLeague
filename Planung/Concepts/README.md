# Paddle League concept review

[Standard scenery](StandardScenery/README.md) covers four playable venues, with concept art and game captures. The [second car studies](CarStudies/README.md) led to Kestrel. The [map studies](MapStudies/README.md) collect ideas for new layouts.

**Since 17 December** — Kestrel replaced Modern Rally as the default car. Modern Rally is still available in the Garage. The direction below describes the first approved style.

15 December 2026 · [Visual plan](../VisualStyles.md)

**Approved direction** — Modern Rally with the sportier body, the white composite ball, both outdoor styles and the Touring menu. Where the studies differ, use the revisions below. Follow the [chassis and wheel dimensions](../VisualStyles.md#23-car-and-ball-fit-checks) when modelling the car. The [implementation plan](../VisualStyles.md#4-phased-plan) includes one in-engine comparison after change 08.

**Saved for later** — C · Electric is a [future car idea](../../TODO.md#after-the-list). Keep the two designs distinct.

## Approved refinements

### Modern Rally with twin exhausts

The sportier version keeps the short spoiler and vertical lights. Smaller windows, graphite wheels and a lower front lip change how the body reads. Each titanium tip should surround an existing boost origin. The chassis and wheel positions stay fixed.

![The revised blue car showing two exhaust outlets and a black diffuser above a front view](Modern-Rally-sport.png)

### Pitch-side menu

Touring keeps the parked car and pitch visible through a pine gradient. Use the cream Lobster wordmark and centered Montserrat labels for Free Play, Play 1v1, Settings, Online, Garage and Quit. A solid honey fill marks the active action. Outline the full selected settings row and use long tracks with white circular thumbs for volume.

Run PaddleLeague.Menu.Views with -MenuScreens to review Home, HomeSettings, Audio and the other screens in the current build. The earlier image below documents the car and scene composition.

![Revised pitch-side menu with the sportier car and Free Play selected](Stadium-menu-sport.png)

### Alpine Dusk under boost

This close view illustrates the boost origins and overhead cables. Use lighter lines in play if the grid competes with the ball. Final camera framing and ball size follow the game.

![Two blue boost plumes coming from the rear exhausts beneath an open cable ceiling](Alpine-Dusk-boost.png)

### Free Play pause and boost meters

16 December 2026. Both designs are in the game. Ball controls moved from the pitch into the pause menu, with **Show while driving** to keep them on screen. All four boost meters can be chosen under **Settings → Video → Boost meter**, and Rising segments is the default. The [README](../../README.md#free-play-ball-controls) describes the current behaviour.

![Free Play pause menu with Resume, Settings and Main Menu beside the five ball controls](FreePlay/Pause.png)

![Four boost meter designs: slim bar, arc dial, rising segments and number only](FreePlay/BoostMeters.png)

## First studies

The first studies show the agreed landscapes, earlier car and initial menu. Camera distance, goal geometry and ball size will follow the game’s existing measurements. The two chase views share a composition so the car, ball and orange goal can be compared directly.

### Stadium

![The blue rally car and white ball on striped grass under the Swiss Alps](Stadium-chase.png)

### Alpine Dusk

![The same scene with ink outlines, a cel-shaded car and painted mountain ridges](Alpine-Dusk-chase.png)

### Pitch-side menu

![Free Play selected beside the parked car in golden light](Stadium-menu.png)

### Modern Rally profile

![Side view of the blue hatchback with short spoiler, flared arches and white wheels](Modern-Rally-profile.png)

## Original car studies

| A · Modern Rally (original study) | B · Retro racing |
|---|---|
| ![Short spoiler, white wheels and upright lights](A-modern-rally.png) | ![Box arches and bronze wheels](B-retro-racing.png) |
| **C · Electric (future idea)** | **D · Track special** |
| ![Smooth panels and a continuous rear light](C-electric.png) | ![Vented fenders and a high rear wing](D-track-special.png) |

## Ball after a blue touch

![White composite ball with curved seams and narrow illuminated inlays](Ball-blue-touch.png)

The background and glazing illustrate the mood. Confirm the ball’s apparent scale and the selected car’s roof clearance in gameplay views.

## Generation prompts

### Refinements

The built-in image generation tool used the following reference images and prompts.

<details>
<summary>Modern Rally, menu and Alpine Dusk revisions</summary>

#### Modern-Rally-sport.png

References — A-modern-rally.png and D-track-special.png

Create a photorealistic design revision of a full-size, sophisticated high-performance rally homologation hatchback, in a premium automotive photography studio. Use reference 1 Modern Rally as the design to refine, reference 2 Track Special only for a restrained touch of sports detailing like the athletic shoulders and forged wheels. Retain the metallic azure blue paint, paired slanted slash headlamps, short roof lip, vertical rear corner lights, compact two-door hatchback form, dark glass and wide stance of reference 1. Make it look like a real adult-scale road-legal performance car, aggressive and purposeful. Resolve the toy look by reducing the height of the window band, slightly raking the windshield and A-pillars, broadening the muscular rear haunches, tightening the wheel arch gaps, lowering the visual belt of the front bumper, and adding a thin satin-black front splitter, crisp side skirts and a subtle pair of recessed hood vents. Realistic fine details for scale: normal size door handles, thin panel seams, black window surrounds, subtle defroster lines, realistic bucket seats, small mirrors, dark graphite open split-spoke motorsport wheels with machined lips, drilled brake discs and amber calipers, sports tyres. The wheels look round with realistic proportions. No balloon tyres. Keep a clean compact roof silhouette with a SHORT roof spoiler, no towering wing.
STAR FEATURE: Two genuine prominent circular deep-bore exhaust outlets at the rear, exactly one on each side inset within the lower bumper, centres at about 27% and 73% across the car width. Satin titanium double walls, slight blue-violet heat staining on silver rolled metal lips, very dark deep open bores, integrated with a sculpted black finned diffuser. These are boost exit ports. No flames in this photo. Do not put exhausts at the front.
A square diptych, top half one complete close rear three-quarter view prominently showing both separate exhausts, bottom half one complete front three-quarter view of the exact same car. Realistic 70mm lens from knee height, soft grey cyc studio, concrete floor and crisp tyre shadows, cinematic strip-light reflections and warm rim light. No background props. Fill the space, leave breathing room around the car, no cropping. No captions, text, letters, badges, logos, plates, stripes, decals, people or watermarks.

#### Stadium-menu-sport.png

References — Stadium-menu.png and Modern-Rally-sport.png

Refine the original game start menu in reference image 1 into a finished, premium motorsport UI. Use the exact revised Azure Blue sports hatchback from the LOWER image in reference 2. Make a single full-bleed 16:9 horizontal video game title screen, same Swiss Alps arena at warm golden hour and same basic left menu/right car composition as reference 1. Keep the wide snowy peaks, pine forest, a softly focused distant recessed wide orange edged goal in stadium arena, several floodlights just turning on, lush pitch-side grass and warm sunlight raking over the paint. The hero on the RIGHT is the sporty blue car with its new graphite wheels, amber brakes, two small hood vents, crisper flared fenders, short spoiler, slashed lights and black front splitter. Low front three quarter, pointing left. Leave daylight around the WHOLE car. Crop no part of car or tyre. No license plates. High-quality realistic materials.
Uplift the left-hand graphic design with considered bespoke typography and a precise selection state while keeping it minimal. Elegant deep midnight blue translucent gradient left third softly blending into photo, barely visible alpine topographic contour lines at bottom left. Main typography near upper left is a strong, custom, condensed forward-leaning athletic wordmark on TWO tightly stacked lines "PADDLE" in ivory and "LEAGUE" in luminous ice blue. The lettering has precise subtle angled cuts in thick strokes, confident and iconic, flat white and blue, never chrome or 3D. A few speed-cut details. Beneath, a narrow gap then a clean column of four interactive actions in white with carefully drawn thin matching line icons, left aligned. First row selected is an ice-blue slanted panel with thin vivid cyan leading stripe and angled right edge, dark navy play icon, dark text "Free Play" and a small paired fast-forward chevron on the right. Then THREE unselected rows on the navy scrim, an understated white line icon and white text each, separated with fine hairlines. EXACTLY "Play 1v1" (two competing flags icon), "Settings" (sliders icon), "Quit" (power icon). Moderate modern geometric athletic sans serif, perfect legibility. Plenty of space. No other words beyond these six lines. No cursor, no extra buttons, no sponsors, no badges, footer or watermarks, no floating particles, no menus covering car. A restrained, polished, immersive console sports game.

#### Alpine-Dusk-boost.png

References — Alpine-Dusk-chase.png and Modern-Rally-sport.png

Use image 1 as the visual style and court reference for a SINGLE new illustrative gameplay concept. Preserve its vibrant and beautiful hand-painted Alpine Dusk art direction, amber snow highlights on violet mountains, deep blue and teal pines, orange goal, turquoise striped grass, cel-shading and vivid crisp ink lines. Use image 2 for the EXACT shape and details of the new car, specifically rear view TOP of image 2, rendered fully as cel shaded 3D with ink outlines. Widescreen 16:9 composition. Camera behind and slightly to one side of the player's blue sporty car on the ground, tilted UP a little as it boosts forward towards a high ball above the pitch. Rear three-quarter perspective, short spoiler, graphite wheels, black finned diffuser with TWO SEPARATE round exhaust outlets, red vertical lights. Car in lower left center facing slightly toward the right. Two short, elegant, visibly separated tapered ice-blue boost plumes with white hot cores start precisely INSIDE the two dark exhausts projecting backwards towards bottom left. Keep the car readable. Ball high right of centre visible against the sky, white composite sphere with sweeping dark seams and tiny blue light details like image 1.
IMPORTANT this is also a study of the clear cable ceiling. Show a clearly readable but subtle perspective grid of thin widely spaced charcoal steel suspension cables over the whole court, spanning between the tops of the fine boundary mesh walls across the top third of the picture, with sky visible through it. The overhead cable grid is a single level horizontal flat plane receding toward the tops of the grandstands, lines in perspective, small delicate join dots at intersections. It is overhead high ABOVE the ball, never a vertical grid over the picture or across the car and ball. Beautiful open golden-pink sky seen through the cables. No solid canopy, no opaque roof. Keep natural alpine skyline through netting. No text, no labels, no UI, no overlays or panels, no diagram, no duplicate cars, no other balls, no badges.

</details>

### Initial concepts

Generated using the built-in image generation tool. Insert the matching letter, title and description into this shared car prompt.

> Create ONE premium automotive design study board in a square format for a fictional, original car-soccer game. TWO photographic renders stacked vertically in one image of the SAME car. This is design option {letter}. Upper half shows complete car from front three-quarter looking slightly down, nose pointing left. Lower half shows the exact same car from rear three-quarter facing away to the right, from a slightly elevated chase camera so we see the tail, roof and side. Give the two views equal space. Keep both cars large, completely in frame and centered horizontally. Use the same high-end seamless soft silver-grey studio floor and backdrop with natural soft tyre contact shadows and warm low sun glints from left in each half. No other objects. A small editorial label at upper left only, precise dark sans-serif text "{letter}   /   {title}". No other writing.
>
> The vehicle is an original unbranded, extremely compact, short and wide two-door sports hatchback, tall square cabin, abbreviated overhangs, unusually wide stance, chunky perfectly round wheels. Rich medium metallic azure blue paint with clear coat, black trim, dark tinted windows allowing a hint of simple bucket seats. Four wheels total, all straight. High-end photorealistic automotive visualization, real rubber, beautiful crisp panel gaps, believable reflections. {description} Keep wheel design, paint, mirrors, windows, spoiler and all details consistent between front and back. Completely original fictional design. No license plates, branding, logos, lettering on car or tyres, badges, drivers, decals, stadium, extra views, technical lines or arrows.

### A · MODERN RALLY

A muscular 2020s all-terrain rally hatchback. Short raised flat hood, wide black honeycomb intake with two small inset circular fog lamps, distinctive short paired white slanted blades for headlights, strong softly squared body-color flared wheel arches edged with narrow black cladding. Short roof lip spoiler, upright tailgate with vertical red corner lights, white multi-spoke rally alloys, chunky performance tyres, short black mud flaps. Confident, playful, planted, robust. No big wing.

### B · RETRO RACING

A tiny 1980s homologation-special race hatchback. Extremely crisp folded-sheetmetal geometry, upright glass, very flat hood, thin full-length black beltline, deep square bolt-on blue box flares with crisp chamfers and tiny exposed fasteners. Twin rectangular glass sealed beam lamps on each side inside a narrow dark slatted grille, black rubber bumper, period bronze mesh wheels with deep polished lips, modest black ducktail, slatted rear window detail, rectangular amber and red segmented tail lamps, a single tailpipe. Charming and mechanical. No modern LEDs.

### C · ELECTRIC

A forward-looking near-future electric city-sprint hatchback. Smooth continuous surfaces, very short pushed-forward nose with closed-off body-color grille and a razor-thin continuous white front LED light ribbon wrapping down at each end. Black floating roof with panoramic glass, seamless smoked window band, flush handles, strong rounded-square haunches, satin silver and black turbine aero-disc rims. Clean vertical hatch tail with one continuous thin red perimeter light and sculpted blue lower bumper. Elegant and futuristic, no exhaust, no wing, no gratuitous vents.

### D · TRACK SPECIAL

A purposeful, lowered closed-course time attack hatchback. The most aggressive and technical of the four. Deep vented wide-body fenders with scalloped air extraction cuts, metallic blue vented bonnet, visible woven carbon fiber front splitter with stays, large functional brake ducts, sharp compact projector lights, graphite open five-spoke forged wheels over large orange calipers, wide track tyres, full side skirts, deep diffuser and a very distinct elevated flat carbon racing wing on two supports above the upright rear hatch. Keep a tall square cabin, short wheelbase and short nose. No livery.

### Follow-up studies

These studies used the built-in image generation tool with the following reference images and prompts.

#### Stadium-chase.png

Reference images — A-modern-rally.png and Ball-blue-touch.png

Use image 1 as the precise vehicle identity reference, rear view on the bottom. Image 2 is the exact ball design and outdoor art direction. Create one immersive 16:9 landscape art-direction still for an original high-end car football game, realistic gameplay CHASE CAMERA. A single metallic azure blue modern rally micro-hatch with the same vertical red tail lamps, rear wiper, white multi-spoke wheels and short lip spoiler, seen from directly behind and slightly above, centered in lower foreground occupying only 19 percent of image width. See the roof, rear and all of the ground contact. One huge white sports ball ahead and a little right, separated from the car in frame. Its real-world diameter is about 1.5 times the entire car LENGTH, nearly three times the roof height. Place the ball several car lengths further from camera so its projected diameter is about 17% of picture width. Preserve reference 2's broad white rounded triangular panels, sweeping charcoal Y seams and small thin blue glowing inlays. Both on close-cropped grass. A very thin subtle painted-looking white ellipse on turf around base of ball. No other cars.
Expansive playable arena with a distant, conspicuously wide rectangular recessed orange-trimmed goal centered on far end, very fine nearly invisible open cable netting above gently banked perimeter, a few small golden flush circular boost pickup pads, crisp white linework and alternating mowed stripes leading into goal. Medium stands left and right with open corners, tiny lively spectators in blue and orange, flags, warm floodlights just turning on. Natural Swiss valley with pine forest and monumental jagged glacial Alps rising above the goal and stands. Golden hour sun from left off-frame, long shadows and warm edge lighting, cool blue snow shadows, exquisite tactile realism and polished paint. Landscape and ball should contrast beautifully like image 2. Crisp focus from turf to peaks. Balanced light, no speed blur. One continuous view, no HUD, UI, text, brands, watermarks, plates, banners with writing, or inset images.

#### Alpine-Dusk-chase.png

Reference images — Stadium-chase.png

Restyle the entire supplied car football gameplay still as a visually striking hand-painted and cel-shaded sports game scene called Alpine Dusk. Make the framing match the source extremely closely for a direct art style comparison. Preserve the exact widescreen aspect, camera location, car and ball positions, their sizes and designs, the visible dark seams and tiny blue light inlays on the ivory ball, the ellipse below the ball, pitch lines, boost pads, low banked walls, orange goal, side stands, flags, pines, glacial mountain ridge and silhouette. Keep the centre of the field completely clear for play.
Make the new art style unmistakable. Beautifully hand-painted distant mountains cut from overlapping indigo, blue and violet shapes with bold brushwork, vivid apricot-gold rim light on textured pink snow, peach clouds and a luminous golden hour sky turning lavender overhead. Sunlight from left. A few cozy amber alpine windows in the middle distance. Hand-inked animated-film quality, boldly graphic cobalt car with crisp, confident dark ink contours, sharply designed cel shadows, simplified highlights and red vertical tail lights, similarly graphic shaded white ball with elegant dark outlines. Stylized, flat painted teal and jade green mown turf bands with long blue-purple shadows and tiny touches of hand-painted gold flecks where light falls. Keep the contrast between the bright modern ball and layered natural Alpine scenery. Graphic and sophisticated, absolutely no photoreal textures anywhere. No lettering, no titles, no HUD, no additional vehicles, no frame or borders, no manga speed lines.

#### Stadium-menu.png

Reference images — A-modern-rally.png and Ball-blue-touch.png

Design a polished 16:9 widescreen start menu concept screenshot for an original car football game. Use precisely image 1's metallic azure blue Modern Rally player car, front three-quarter view from wheel height with nose pointing left. Keep the paired slash headlights, honeycomb grille and fog lamps, white multi-spoke wheels, muscular compact hatch body, dark windows, short spoiler, no badges. Entire car visible parked on trimmed turf at pitch-side on the right, centered at 70% width, occupying about 49% of the screen width. Use image 2 for the lighting and alpine setting only. The pitch opens up behind it, medium modern alpine stands with a few floodlights just turning on, a far recessed orange goal, pines, spectacular snowy Swiss Alps with warm sunset side-light. Luminous realistic golden hour reflections on the car. Selective depth of field keeps the car tack sharp while keeping mountain silhouette and stadium recognizable. No ball in this shot.
UI is restrained Swiss modern typography over the left third of the picture with a smooth soft deep navy translucent scrim fading into the scene toward center. Generous left margin. Prominent bold white title, two lines, exactly "PADDLE" over "LEAGUE". Below a generous gap, exactly four vertically aligned menu items in a clean, medium-weight sans serif with clear spacing. First line "Free Play" is selected with a clean solid ivory gently rounded rectangular bar behind dark navy type and a small blue right chevron aligned to its right edge. The next three lines are plain white text "Play 1v1", "Settings", "Quit". Left edges of text aligned and no other UI. No other words, tiny print, manufacturer logos, extra overlays, HUD or watermark. Exactly one continuous cinematic scene with perfectly legible clean menu.

#### Modern-Rally-profile.png

Reference images — A-modern-rally.png

Image 1 shows two views of ONE specific original car. Produce a single photoreal industrial design studio render in landscape 16:9. Pure SIDE ELEVATION of the same metallic azure blue Modern Rally two-door compact sports hatchback, nose facing left. Show exactly ONE car in dead-on side profile, both visible wheels circular, wheel centres level, no perspective foreshortening. Preserve exactly the reference blue shell, short hood, squared haunches, black arch trims, white multi-spoke wheels with dark thick rubber and black mudflaps, crisp shoulder, single door and small rear quarter window, tinted windows with simple seats, short roof lip and vertical red tail lamp. Very compact with unusually short overall length and chunky round wheels. Roughly 2.1:1 silhouette length to total height and 62% wheelbase to overall length. Premium neutral silver-gray studio floor and seamless background, warm side light, fill the width with breathing room on every side, wheel contact shadows. No badges, text, graphics, license plates, other views or labels, no large wing, no scenery.

### Ball

Create a photorealistic sports product concept photograph for an original car football game. Landscape 3:2 composition, one single huge perfectly round futuristic ball resting on a striped, freshly cut real grass pitch in a medium open corner Swiss Alpine stadium during golden hour. Low camera from just above the grass, long lens, soft bokeh of warm lights, dark conifers and glacial mountains far behind. The entire sphere is in frame, 80 percent of the height of the photo with breathing room and a contact shadow. Diameter is 2.74 meters so grass blades at the base are very short by comparison. Original industrial sports design with mostly warm white satin composite shell, fine dimple microtexture, broad interlocking curved triangular white panels separated by narrow recessed dark charcoal rubber seams. Several seams branch into a distinctive original pattern of offset rounded Y junctions. A few tasteful narrow inlaid ice-blue illuminated arcs integrated into the seams signal a recent blue team touch, readable in the sunlight, no bloom haze. One broad uninterrupted white area catches the light. The design is made for recognition from far away. Stunning realistic material response and detail, soft bright key light from camera left, warm sunlight raking over the white ball, cool sky reflections, dark contact with turf. No brand, logos, writing, hexagon grid, mechanical hubs, bolts, metal machinery, large dark areas, floating ball, other balls, graphic overlays, cars or people.
