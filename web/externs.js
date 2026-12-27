/** @externs
 * Names Closure must leave alone in ARC's web-small build (./build.sh web-small, build.bat web-small; ARC 0.10.74): browser features too new for its own
 * lists, and what ARC puts on Module for the page. Closure renames every other property it doesn't know, without a word: the feature then just stops
 * working. A game with its own JavaScript (EM_JS) can bring a second file like this: web/externs.js in the game's folder.
 */
/** @type {?} */ Object.prototype.arcCommand;
/** @type {?} */ Object.prototype.arcAudio;
/** @type {?} */ Object.prototype.arcUrl;
/** @type {?} */ Object.prototype.getLayoutMap;
/** @type {?} */ Object.prototype.unadjustedMovement;
/** @type {?} */ Object.prototype.userActivation;
/** @type {?} */ Object.prototype.clipControlEXT;
/** @type {?} */ Object.prototype.LOWER_LEFT_EXT;
/** @type {?} */ Object.prototype.NEGATIVE_ONE_TO_ONE_EXT;
/** @type {?} */ Object.prototype.ZERO_TO_ONE_EXT;
/** @type {?} */ Object.prototype.playEffect;
/** @type {?} */ Object.prototype.startDelay;
/** @type {?} */ Object.prototype.strongMagnitude;
/** @type {?} */ Object.prototype.weakMagnitude;
