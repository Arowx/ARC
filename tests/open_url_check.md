# arc_open_url (0.10.73)

What a button's link opens can be checked without a browser: headless runs open nothing and say which address it was.

```arc-check
game samples/demo/demo.c
do step 10
expect url_opened missing
do open_url https://arowx.itch.io/tidepunk
do step 2
expect url_opened == "https://arowx.itch.io/tidepunk"
expect urls_opened == 1
do open_url https://arowx.itch.io/tidepunk
do step 2
expect urls_opened == 1
do step 120
do open_url https://arowx.itch.io/tidepunk
do step 2
expect urls_opened == 2
do open_url file:///etc/passwd
do step 2
expect url_opened == "https://arowx.itch.io/tidepunk"
expect urls_opened == 2
```
