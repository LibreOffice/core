/* -*- js-indent-level: 8 -*- */

/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

/*
 * Curtains transition: the leaving slide splits at its vertical center line, and its two halves are
 * gathered into pleated curtains towards the slide edges, uncovering the static entering slide. The
 * curtains swing back inwards once, then open out and leave the slide at its edges.
 */

declare var SlideShow: any;

class CurtainsTransitionImp extends SimpleTransition {
	// A curtain only changes across its width, so it needs more columns than rows.
	private static readonly columns = 128;
	private static readonly rows = 16;
	// The entering slide is a single quad at the start of the mesh.
	private static readonly enteringVertexCount = 6;

	// The time, the covered part of its half of the slide at the middle of a curtain's height, and
	// how much more a curtain covers at its bottom than at its top. Early on, the hem lags behind
	// the top; at the widest opening, it swings out ahead of it; during the swing back, it lags
	// again. The curtains are gone at 0.86, and nothing moves after that.
	// prettier-ignore
	private static readonly keyframes: [number, number, number][] = [
		[0.0, 1.0, 0.0],
		[0.1, 0.956, 0.1],
		[0.15, 0.875, 0.195],
		[0.2, 0.789, 0.164],
		[0.3, 0.578, -0.047],
		[0.4, 0.492, -0.223],
		[0.5, 0.569, -0.059],
		[0.6, 0.691, 0.207],
		[0.62, 0.698, 0.26],
		[0.7, 0.603, 0.484],
		[0.8, 0.186, 0.3],
		[0.84, 0.016, 0.15],
		[0.86, -0.12, 0.0],
		[1.0, -0.12, 0.0],
	];

	// Set once the mesh is uploaded, which happens inside the base class constructor.
	private curtainsVertexCount!: number;

	constructor(transitionParameters: TransitionParameters3D) {
		super(transitionParameters);
	}

	public override initWebglFlags(): void {
		if (this.context.isDisposed()) return;

		// The curtains are drawn over the entering slide, and neither curtain overlaps itself or
		// the other one.
		this.gl.disable(this.gl.DEPTH_TEST);
		this.gl.disable(this.gl.CULL_FACE);
		this.gl.disable(this.gl.BLEND);
	}

	public override initBuffers(): void {
		if (this.curtainsVertexCount) return;

		const vertexCount = this.uploadMesh(CurtainsTransitionImp.buildMesh(), 3, [
			['a_vertex', 3, 0],
		]);
		this.curtainsVertexCount =
			vertexCount - CurtainsTransitionImp.enteringVertexCount;
	}

	// A vertex is its material coordinate across a curtain, its position from the top of the slide
	// and the side of the curtain: the vertex shader works out where that point is during the
	// transition.
	private static buildMesh(): Float32Array {
		const columns = CurtainsTransitionImp.columns;
		const rows = CurtainsTransitionImp.rows;
		const data: number[] = [];
		const pushQuad = (
			left: number,
			top: number,
			right: number,
			bottom: number,
			side: number,
		) => {
			data.push(left, top, side, left, bottom, side, right, top, side);
			data.push(right, top, side, left, bottom, side, right, bottom, side);
		};

		pushQuad(0, 0, 1, 1, 0);
		for (const side of [-1, 1]) {
			for (let row = 0; row < rows; ++row) {
				for (let column = 0; column < columns; ++column) {
					pushQuad(
						column / columns,
						row / rows,
						(column + 1) / columns,
						(row + 1) / rows,
						side,
					);
				}
			}
		}
		return new Float32Array(data);
	}

	// Interpolates the given column of the keyframes at time t, so the curtains don't move past
	// the keyframes between two of them.
	private static interpolate(t: number, column: number): number {
		const keys = CurtainsTransitionImp.keyframes;
		const count = keys.length;
		if (t <= keys[0][0]) return keys[0][column];
		if (t >= keys[count - 1][0]) return keys[count - 1][column];

		const length = (i: number) => keys[i + 1][0] - keys[i][0];
		const slope = (i: number) =>
			(keys[i + 1][column] - keys[i][column]) / length(i);
		const tangent = (i: number) => {
			if (i == 0) return slope(0);
			if (i == count - 1) return slope(count - 2);
			const before = slope(i - 1);
			const after = slope(i);
			// Flat at a turning point, so it stays a turning point.
			if (before * after <= 0) return 0;
			// A weighted harmonic mean of the two slopes.
			const weightBefore = 2 * length(i) + length(i - 1);
			const weightAfter = length(i) + 2 * length(i - 1);
			return (
				(weightBefore + weightAfter) /
				(weightBefore / before + weightAfter / after)
			);
		};

		let i = 0;
		while (t > keys[i + 1][0]) ++i;
		const h = length(i);
		const s = (t - keys[i][0]) / h;
		const s2 = s * s;
		const s3 = s2 * s;
		return (
			(2 * s3 - 3 * s2 + 1) * keys[i][column] +
			(s3 - 2 * s2 + s) * h * tangent(i) +
			(-2 * s3 + 3 * s2) * keys[i + 1][column] +
			(s3 - s2) * h * tangent(i + 1)
		);
	}

	protected getVertexShader(): string {
		return SlideshowShaders['CurtainsTransition.vert.glsl'];
	}

	protected getFragmentShader(): string {
		return SlideshowShaders['CurtainsTransition.frag.glsl'];
	}

	// Draws one frame, called from render() on each requestAnimationFrame() tick. t is 0..1.
	public override displaySlides_(t: number): void {
		const gl = this.gl;
		gl.uniform1f(
			gl.getUniformLocation(this.program, 'u_width'),
			CurtainsTransitionImp.interpolate(t, 1),
		);
		gl.uniform1f(
			gl.getUniformLocation(this.program, 'u_hem'),
			CurtainsTransitionImp.interpolate(t, 2),
		);
		gl.activeTexture(gl.TEXTURE0);
		gl.uniform1i(gl.getUniformLocation(this.program, 'slideTexture'), 0);

		// The entering slide is texture 1, static in the background:
		gl.bindTexture(gl.TEXTURE_2D, this.textures[1]);
		gl.drawArrays(gl.TRIANGLES, 0, CurtainsTransitionImp.enteringVertexCount);

		// The leaving slide is texture 0, the two curtains in front of it:
		gl.bindTexture(gl.TEXTURE_2D, this.textures[0]);
		gl.drawArrays(
			gl.TRIANGLES,
			CurtainsTransitionImp.enteringVertexCount,
			this.curtainsVertexCount,
		);
	}
}

function CurtainsTransition(transitionParameters: TransitionParameters) {
	const newTransitionParameters: TransitionParameters3D = {
		...transitionParameters,
		leavingPrimitives: [],
		enteringPrimitives: [],
		allOperations: [],
	};

	return new CurtainsTransitionImp(newTransitionParameters);
}

SlideShow.CurtainsTransition = CurtainsTransition;
