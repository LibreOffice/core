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
 * Component.Base - base class for JSDialog components, wrappers which encapsulate
 *                  target DOM container and it's dedicated JSBuilder, it also receives
 *                  messages from JSDialogMessageRouter
 */

abstract class JSDialogComponent {
	protected map: MapInterface;
	protected name: string;
	protected builder?: JSBuilder;
	protected container?: HTMLElement;
	protected allowedJsonType: string;
	protected model: JSDialogModelState;

	constructor(map: MapInterface, name: string, allowedJsonType: string) {
		this.map = map;
		this.name = name;
		this.allowedJsonType = allowedJsonType;
		this.model = new JSDialogModelState(name);
	}

	public getContainer(): HTMLElement | undefined {
		return this.container;
	}

	/// connects component to the JSDialogMessageRouter
	protected registerMessageHandlers() {
		this.map.on('jsdialogupdate', this.onJSUpdate, this);
		this.map.on('jsdialogaction', this.onJSAction, this);
	}

	/// disconnects component from JSDialogMessageRouter
	protected unregisterMessageHandlers() {
		this.map.off('jsdialogupdate', this.onJSUpdate, this);
		this.map.off('jsdialogaction', this.onJSAction, this);
	}

	/// create JSBuilder instance for this component
	protected abstract createBuilder(): void;

	/// assign or create container for the component
	protected abstract setupContainer(parentContainer?: HTMLElement): void;

	/// The allowed JSON type of the component whose full build last filled each container.
	/// Held as plain component state in a WeakMap, so recording an owner writes no DOM
	/// attribute and an entry lives exactly as long as its container element.
	private static containerContentOwner = new WeakMap<HTMLElement, string>();

	/// Widgets in the container belong to the component that last built its full content.
	/// A widget patch finds its target by id inside the container, so patches are applied
	/// only while this component owns the content.
	protected ownsContainerContent(): boolean {
		if (!this.container) return false;

		const owner = JSDialogComponent.containerContentOwner.get(this.container);
		return !owner || owner === this.allowedJsonType;
	}

	/// records this component as the owner of the container content
	protected markContainerContentOwner(): void {
		if (this.container)
			JSDialogComponent.containerContentOwner.set(
				this.container,
				this.allowedJsonType,
			);
	}

	/// handle update message
	protected onJSUpdate(e: { data: UpdateData }) {
		const data = e.data;

		if (data.jsontype !== this.allowedJsonType) return false;

		if (!data.control.id) {
			app.console.debug('Missing "control.id" in update message');
			return false;
		}

		if (this.model) this.model.widgetUpdate(data.control);

		if (!this.container) return false;

		if (!this.builder) return false;

		app.console.debug(
			(
				'Component ' +
					this.name +
					' handles update message: ' +
					JSDialog.verbose
			) ?
				this.model.safeStringify(data.control)
			:	data.control.id,
		);

		if (!this.ownsContainerContent()) return false;

		this.builder.updateWidget(this.container, data.control);

		return true;
	}

	/// handle action message
	protected onJSAction(e: { data: ActionData }) {
		const data = e.data;

		if (data.jsontype !== this.allowedJsonType) return false;

		if (!data.data.control_id) {
			app.console.debug('Missing "control_id" in action message');
			return false;
		}

		if (this.model) this.model.widgetAction(data);

		if (!this.builder) return false;

		if (!this.container) return false;

		app.console.debug(
			(
				'Component ' +
					this.name +
					' handles action message: ' +
					JSDialog.verbose
			) ?
				this.model.safeStringify(data.data)
			:	data.data.control_id,
		);

		if (!this.ownsContainerContent()) return false;

		this.builder.executeAction(() => this.container, data.data);

		return true;
	}

	// tabs related - JSBuilder might want to put tabs into component

	public getTabs(): any[] {
		return [];
	}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	public setTabs(tabs: any[]) {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	public selectedTab(id: string) {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	public showTabs() {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	public hideTabs() {}

	// customization

	/// shows item with given id and returns true if it was found
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	public showItem(id: string, show?: boolean): boolean {
		return false;
	}

	/// hides item with given id and returns true if it was found
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	public hideItem(id: string): boolean {
		return false;
	}
}
