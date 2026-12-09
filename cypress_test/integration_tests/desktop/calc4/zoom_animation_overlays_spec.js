/* -*- js-indent-level: 8 -*- */
/* global describe it cy require beforeEach expect */

var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');
var desktopHelper = require('../../common/desktop_helper');

/*
	The zoom buttons animate the zoom. For its length the canvas shows the sheet as it was, scaled
	round the point the zoom keeps. What is drawn over the cells - the cell cursor, the mark of a
	comment, the handles of a selected shape and the lines of frozen panes - moves with the cells
	in every frame, and stands on its cell again once the zoom is done.

	Places are in canvas pixels from the corner of the document area.
*/

// How far a place may lie from where it is expected. The cells are placed on whole pixels, and a
// frame rounds the place of each tile down.
var tolerance = 2;

// The kinds of the eight handles that scale a shape.
var scalingKinds = ['1', '2', '3', '4', '5', '6', '7', '8'];

function relative(win, x, y) {
	var anchor = win.app.sectionContainer.getDocumentAnchor();
	return [x - anchor[0], y - anchor[1]];
}

// The cell cursor as it is drawn, or null when none is.
function cellCursor(win) {
	var section = win.app.sectionContainer.getSectionWithName(win.app.CSections.CellCursor.name);
	var rectangle = section.getDrawnRectangle();
	if (!rectangle) return null;
	var place = relative(win, rectangle.v1X, rectangle.v1Y);
	return { x: place[0], y: place[1], width: rectangle.pWidth, height: rectangle.pHeight };
}

function commentOfTheTestDocument(win) {
	var list = win.app.sectionContainer.getSectionWithName(win.app.CSections.CommentList.name);
	return list.sectionProperties.commentList.find(function(one) {
		return one.sectionProperties.data.text.indexOf('Marked cell') !== -1;
	});
}

/*
	Keeps where the mark of the comment of the test document is drawn each time it is drawn: the
	point its outline starts at, which is the upper corner of the cell it marks, and the scale of
	the zoom animation frame it was drawn in, null outside a frame. Null until it is drawn.
*/
function watchTheCommentMark(win) {
	var mark = { x: null, y: null, scale: null };
	cy.getFrameWindow().should(function() {
		expect(commentOfTheTestDocument(win), 'the comment of E10').to.not.be.undefined;
	});
	cy.then(function() {
		var comment = commentOfTheTestDocument(win);
		var draw = Object.getPrototypeOf(comment).onDraw;
		var moveTo = win.Path2D.prototype.moveTo;
		comment.onDraw = function() {
			var start = null;
			win.Path2D.prototype.moveTo = function(x, y) {
				if (!start) start = [x, y];
				return moveTo.call(this, x, y);
			};
			try {
				draw.apply(this, arguments);
			} finally {
				win.Path2D.prototype.moveTo = moveTo;
			}
			if (!start) return;
			var place = relative(win, this.myTopLeft[0] + start[0], this.myTopLeft[1] + start[1]);
			mark.x = place[0];
			mark.y = place[1];
			var painter = win.app.map._docLayer._painter;
			mark.scale = painter._inZoomAnim ? painter.zoomFrameScale() : null;
		};
		win.app.sectionContainer.requestReDraw();
	});
	return mark;
}

// The handles that scale the selected shape, by their kind, where they are drawn.
function scalingHandles(win) {
	var places = {};
	var selection = win.app.definitions.graphicSelection.selectionSection;
	if (selection) {
		// The view draws from vector primitives and works the handles out itself.
		selection.handles().forEach(function(handle) {
			if (scalingKinds.indexOf(handle.kind) === -1) return;
			var point = new win.cool.SimplePoint(handle.point.x, handle.point.y);
			places[handle.kind] = relative(win, point.vX, point.vY);
		});
		return places;
	}

	var section = win.app.sectionContainer.getSectionWithName(
		win.app.CSections.ShapeHandlesSection.name);
	if (!section) return places;
	section.sectionProperties.subSections.forEach(function(handle) {
		var info = handle.sectionProperties.ownInfo;
		if (!info || scalingKinds.indexOf(info.kind) === -1) return;
		places[info.kind] = relative(win, handle.documentPosition.vX, handle.documentPosition.vY);
	});
	return places;
}

// The middle of the shape of the test document, 12 cm across and 8.5 cm down.
function middleOfTheShape(win) {
	var point = new win.cool.SimplePoint(12 * 567, 8.5 * 567);
	return relative(win, point.vX, point.vY);
}

function clickTheDocument(win, place) {
	cy.then(function() {
		var anchor = win.app.sectionContainer.getDocumentAnchor();
		var dpiScale = win.app.dpiScale;
		var canvas = win.document.getElementById('canvas-container').getBoundingClientRect();
		cy.cGet('body').click(
			canvas.left + (anchor[0] + place[0]) / dpiScale,
			canvas.top + (anchor[1] + place[1]) / dpiScale);
	});
}

/*
	Keeps where the lines of the frozen panes are drawn each time they are drawn: the vertical one
	at the X it starts at, the horizontal one at the Y it starts at, null for a line not drawn.
*/
function watchTheSplitLines(win) {
	var lines = { vertical: null, horizontal: null };
	cy.then(function() {
		var splitter = win.app.sectionContainer.getSectionWithName(win.app.CSections.Splitter.name);
		var draw = Object.getPrototypeOf(splitter).onDraw;
		var fillRect = win.CanvasRenderingContext2D.prototype.fillRect;
		splitter.onDraw = function() {
			var context = this.context;
			var drawn = [];
			context.fillRect = function(x, y, width, height) {
				drawn.push({ x: x, y: y, width: width, height: height });
				return fillRect.call(this, x, y, width, height);
			};
			try {
				draw.apply(this, arguments);
			} finally {
				delete context.fillRect;
			}
			var vertical = drawn.find(function(one) { return one.height > one.width; });
			var horizontal = drawn.find(function(one) { return one.width > one.height; });
			lines.vertical = vertical ? vertical.x : null;
			lines.horizontal = horizontal ? horizontal.y : null;
		};
		win.app.sectionContainer.requestReDraw();
	});
	return lines;
}

/*
	Zooms in with the zoom button, with the animation the user sees. Returns the point the zoom
	keeps, as the view showed it before the zoom, and what measure finds in the last frame drawn
	while the zoom animated, along with the scale of that frame. The last frame is the one scaled
	the most, so a place that does not follow the scale is furthest off in it.
*/
function zoomInWithAnimation(win, measure) {
	var record = { pivot: null, frame: null, error: null };
	var duration;

	cy.then(function() {
		var container = win.app.sectionContainer;
		var layout = win.app.activeDocument.activeLayout;
		var painter = win.app.map._docLayer._painter;
		var zoom = container.getSectionWithName(win.app.CSections.ZoomControl.name);

		var beginZoom = layout.beginZoom;
		layout.beginZoom = function(anchor) {
			record.pivot = relative(win, anchor.vX, anchor.vY);
			return beginZoom.apply(this, arguments);
		};

		var drawSections = container.drawSections;
		container.drawSections = function() {
			var result = drawSections.apply(this, arguments);
			if (this.isInZoomAnimation()) {
				var scale = painter.zoomFrameScale();
				if (scale && scale > 1.05) {
					// An exception in an animation frame reaches no test, so it is kept.
					try {
						record.frame = Object.assign({ scale: scale }, measure(win));
					} catch (error) {
						record.error = String(error);
					}
				}
			}
			return result;
		};

		// The animation runs for a second, so that a loaded machine still draws frames in the
		// middle of it.
		duration = zoom.zoomDurationMs;
		zoom.zoomDurationMs = 1000;

		// The test build zooms in one step. The user sees the animated zoom, so turn the
		// animation on for this zoom.
		win.L.Browser.cypressTest = false;
	});

	desktopHelper.zoomIn();

	cy.then(function() {
		win.L.Browser.cypressTest = true;
	});
	cy.then(function() {
		return helper.waitForCanvasAnimation(win);
	});
	helper.processToIdle(win);

	cy.then(function() {
		var container = win.app.sectionContainer;
		delete container.drawSections;
		delete win.app.activeDocument.activeLayout.beginZoom;
		container.getSectionWithName(win.app.CSections.ZoomControl.name).zoomDurationMs = duration;

		expect(record.error, 'no error while measuring the frame').to.be.null;
		expect(record.pivot, 'precondition: the zoom was animated').to.not.be.null;
		expect(record.frame, 'precondition: a frame was drawn while the zoom animated').to.not.be.null;
	});

	return record;
}

/*
	Where the tiles of a frame show a point that the view showed at "before". The frame scales the
	sheet round the point the zoom keeps. A frozen pane scales from the corner of the document
	area, so the free pane starts where the frozen panes end in the frame.
*/
function placeInTheFrame(before, pivot, split, scale) {
	return (before - pivot) * scale + pivot + split * (scale - 1);
}

function expectNear(actual, expected, label) {
	expect(actual, label).to.be.closeTo(expected, tolerance);
}

// Waits until the cell cursor stands on its cell rather than sliding to it, and returns it.
function settledCellCursor(win, result) {
	cy.getFrameWindow().should(function() {
		var target = win.app.calc.cellCursor.rectangle;
		var cursor = cellCursor(win);
		expect(cursor, 'the cell cursor').to.not.be.null;
		var place = new win.cool.SimplePoint(target.x1, target.y1);
		var at = relative(win, place.vX, place.vY);
		expect([cursor.x, cursor.y], 'the cell cursor stands on its cell').to.deep.equal(at);
		Object.assign(result, cursor);
	});
}

[['tiles', 'vector=false'], ['vector primitives', 'vector=true']].forEach(function(mode) {

	describe(['tagdesktop'], 'A Calc zoom animation drawn from ' + mode[0], function() {

		beforeEach(function() {
			// The sheet has a comment on E10 and a shape over rows 15 to 24, from column D on.
			helper.setupAndLoadDocument('calc/zoom_frame_overlays.fods', false, false, undefined, mode[1]);
			cy.getFrameWindow().then(function(win) {
				this.win = win;
			}.bind(this));
		});

		it('the cell cursor and the mark of a comment move with the cells', function() {
			var win = this.win;
			var cursor = {};
			var comment = {};

			var mark = watchTheCommentMark(win);

			// The zoom keeps the cell cursor in place, so it is on another cell than the comment.
			calcHelper.enterCellAddressAndConfirm(win, 'B3');
			settledCellCursor(win, cursor);
			cy.getFrameWindow().should(function() {
				expect(mark.x, 'the mark of the comment of E10 is drawn').to.not.be.null;
				Object.assign(comment, mark);
			});

			var record = zoomInWithAnimation(win, function(w) {
				return { cursor: cellCursor(w), comment: { x: mark.x, y: mark.y, scale: mark.scale } };
			});

			cy.then(function() {
				var frame = record.frame;
				var pivot = record.pivot;
				expectNear(pivot[0], cursor.x, 'precondition: the zoom keeps the cell cursor, X');
				expectNear(pivot[1], cursor.y, 'precondition: the zoom keeps the cell cursor, Y');

				expectNear(frame.cursor.x, placeInTheFrame(cursor.x, pivot[0], 0, frame.scale), 'cell cursor X');
				expectNear(frame.cursor.y, placeInTheFrame(cursor.y, pivot[1], 0, frame.scale), 'cell cursor Y');
				expectNear(frame.cursor.width, cursor.width * frame.scale, 'cell cursor width');
				expectNear(frame.cursor.height, cursor.height * frame.scale, 'cell cursor height');

				expect(frame.comment.scale, 'the comment mark is drawn in the frame').to.equal(frame.scale);
				expectNear(frame.comment.x, placeInTheFrame(comment.x, pivot[0], 0, frame.scale), 'comment mark X');
				expectNear(frame.comment.y, placeInTheFrame(comment.y, pivot[1], 0, frame.scale), 'comment mark Y');
			});

			// Once the zoom is done, the mark stands on the corner of its cell.
			var onTheComment = {};
			calcHelper.enterCellAddressAndConfirm(win, 'E10');
			settledCellCursor(win, onTheComment);
			cy.getFrameWindow().should(function() {
				expectNear(mark.x, onTheComment.x + onTheComment.width, 'comment mark X after the zoom');
				expectNear(mark.y, onTheComment.y, 'comment mark Y after the zoom');
			});
		});

		it('the handles of a selected shape move with the shape and stay on it', function() {
			var win = this.win;
			var before = {};

			calcHelper.enterCellAddressAndConfirm(win, 'B3');
			cy.then(function() {
				clickTheDocument(win, middleOfTheShape(win));
			});
			cy.getFrameWindow().should(function() {
				var handles = scalingHandles(win);
				expect(Object.keys(handles), 'the scaling handles of the shape').to.have.length(8);
				Object.assign(before, handles);
			});
			helper.processToIdle(win);

			var record = zoomInWithAnimation(win, function(w) {
				return { handles: scalingHandles(w) };
			});

			cy.then(function() {
				var frame = record.frame;
				var pivot = record.pivot;
				scalingKinds.forEach(function(kind) {
					expect(frame.handles[kind], 'handle ' + kind + ' in the frame').to.not.be.undefined;
					expectNear(frame.handles[kind][0],
						placeInTheFrame(before[kind][0], pivot[0], 0, frame.scale), 'handle ' + kind + ' X');
					expectNear(frame.handles[kind][1],
						placeInTheFrame(before[kind][1], pivot[1], 0, frame.scale), 'handle ' + kind + ' Y');
				});
			});

			// Once the zoom is done, the handles stand where selecting the shape again puts them.
			var after = {};
			cy.getFrameWindow().should(function() {
				var handles = scalingHandles(win);
				expect(Object.keys(handles), 'the scaling handles after the zoom').to.have.length(8);
				Object.assign(after, handles);
			});

			helper.typeIntoDocument('{esc}');
			helper.processToIdle(win);
			cy.getFrameWindow().should(function() {
				expect(Object.keys(scalingHandles(win)), 'the shape is no longer selected').to.have.length(0);
			});

			cy.then(function() {
				// The middle of the shape, between the opposite corners.
				clickTheDocument(win, [(after['1'][0] + after['8'][0]) / 2, (after['1'][1] + after['8'][1]) / 2]);
			});
			cy.getFrameWindow().should(function() {
				var handles = scalingHandles(win);
				expect(Object.keys(handles), 'the scaling handles of the shape selected again').to.have.length(8);
				scalingKinds.forEach(function(kind) {
					expectNear(after[kind][0], handles[kind][0], 'handle ' + kind + ' X after the zoom');
					expectNear(after[kind][1], handles[kind][1], 'handle ' + kind + ' Y after the zoom');
				});
			});
		});

		it('the lines of frozen panes move with the panes, and so does what is drawn over the cells', function() {
			var win = this.win;
			var cursor = {};
			var comment = {};
			var split = {};
			var firstFreeCell = {};

			// Freeze rows 1 and 2 and columns A and B.
			calcHelper.enterCellAddressAndConfirm(win, 'C3');
			cy.then(function() {
				win.app.map.sendUnoCommand('.uno:FreezePanes');
			});
			helper.waitForMapState('.uno:FreezePanes', 'true');
			settledCellCursor(win, firstFreeCell);
			var lines = watchTheSplitLines(win);
			var mark = watchTheCommentMark(win);

			// The cell cursor and the comment are in the free pane.
			calcHelper.enterCellAddressAndConfirm(win, 'F14');
			settledCellCursor(win, cursor);
			cy.getFrameWindow().should(function() {
				expect(lines.vertical, 'the line right of the frozen columns').to.be.greaterThan(0);
				expect(lines.horizontal, 'the line under the frozen rows').to.be.greaterThan(0);
				expect(mark.x, 'the mark of the comment of E10 is drawn').to.not.be.null;
				Object.assign(comment, mark);
				split.x = lines.vertical;
				split.y = lines.horizontal;
			});

			var record = zoomInWithAnimation(win, function(w) {
				return {
					vertical: lines.vertical,
					horizontal: lines.horizontal,
					cursor: cellCursor(w),
					comment: { x: mark.x, y: mark.y, scale: mark.scale },
				};
			});

			cy.then(function() {
				var frame = record.frame;
				var pivot = record.pivot;
				var scale = frame.scale;

				expectNear(frame.vertical, split.x * scale, 'vertical line X');
				expectNear(frame.horizontal, split.y * scale, 'horizontal line Y');

				expectNear(frame.cursor.x, placeInTheFrame(cursor.x, pivot[0], split.x, scale), 'cell cursor X');
				expectNear(frame.cursor.y, placeInTheFrame(cursor.y, pivot[1], split.y, scale), 'cell cursor Y');

				expect(frame.comment.scale, 'the comment mark is drawn in the frame').to.equal(scale);
				expectNear(frame.comment.x, placeInTheFrame(comment.x, pivot[0], split.x, scale), 'comment mark X');
				expectNear(frame.comment.y, placeInTheFrame(comment.y, pivot[1], split.y, scale), 'comment mark Y');
			});

			// Once the zoom is done, the lines lie against the first free cell as they did before
			// it, and the mark stands on the corner of its cell.
			var firstFreeCellAfter = {};
			calcHelper.enterCellAddressAndConfirm(win, 'C3');
			settledCellCursor(win, firstFreeCellAfter);
			cy.getFrameWindow().should(function() {
				expectNear(lines.vertical - firstFreeCellAfter.x, split.x - firstFreeCell.x, 'vertical line X after the zoom');
				expectNear(lines.horizontal - firstFreeCellAfter.y, split.y - firstFreeCell.y, 'horizontal line Y after the zoom');
			});

			var onTheComment = {};
			calcHelper.enterCellAddressAndConfirm(win, 'E10');
			settledCellCursor(win, onTheComment);
			cy.getFrameWindow().should(function() {
				expectNear(mark.x, onTheComment.x + onTheComment.width, 'comment mark X after the zoom');
				expectNear(mark.y, onTheComment.y, 'comment mark Y after the zoom');
			});
		});
	});

});
