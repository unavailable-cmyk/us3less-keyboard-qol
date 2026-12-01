# Temporary setup layout tuning

UKQ seeds an editable layout file at:

`geode/config/us3lesscreator.useless-keyboard-qol/ui/SetupPopup.json`

The file is read whenever setup opens. Edit it, then close and reopen setup from
the UKQ mod settings to preview the changes. The setup save file remains
separate in the mod's save directory.

The node tree follows EasierTextures' `after-transition` / `children.node` /
`attributes` convention. `position` values are absolute Cocos coordinates in the
node's parent space; `content-size` uses `{ "width": ..., "height": ... }`, and
`scale` uses `{ "x": ..., "y": ... }`. `rotation` and `visible` are also
supported. The popup window's responsive size uses UKQ's `_ukq.window` extension
with `width-ratio` and `height-ratio` values between 0 and 1.

Stable `ukq.setup.*` IDs identify the close control, panel, labels, progress display and buttons.
For buttons, changing `content-size` resizes the artwork and hitbox together so
their alignment remains intact. The layout loader accepts either this UKQ
template or a version-1 EasierTextures `_bridge` document and reads only these
standard visual attributes. Invalid JSON is left untouched and responsive
defaults are used until the file is corrected.

EasierTextures' current automatic replay is scoped to `MenuLayer` descendants;
the UKQ setup screen is a Geode popup outside that tree. UKQ therefore reads the
same node-attribute shape from its own config path instead of adding popup
specific behavior to EasierTextures. In-game EasierTextures canvas editing is
therefore limited to nodes it can reach; use UKQ's config file to tune this
popup, then send the finished JSON back so its chosen transforms can be made
the source defaults.
