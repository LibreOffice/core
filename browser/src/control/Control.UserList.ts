// @ts-strict-ignore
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
 * window.L.Control.UserList
 */
/* global app */

interface UserExtraInfo {
	avatar: string;
}

interface User {
	userId: string;
	username: string;
	extraInfo: UserExtraInfo;
	color: string;
	readonly: boolean;
	parked: boolean;
	// The view through which another document reads this one. Nobody looks through it.
	remoteLink: boolean;
	you: boolean;
	cachedHeaderAvatar?: HTMLImageElement;
	cachedUserListAvatar?: HTMLImageElement;
	cachedSlideAvatar?: HTMLImageElement;
}

interface UserEvent {
	viewId: number;
	userId: string;
	username: string;
	extraInfo: UserExtraInfo;
	readonly: boolean;
	parked: boolean;
	remoteLink: boolean;
}

interface ViewParkedEvent {
	viewId: number;
	parked: boolean;
}

interface ViewReadOnlyEvent {
	viewId: number;
	readonly: boolean;
}

class UserList extends window.L.Control {
	options: {
		userLimitHeader: number;
		userLimitHeaderWhenFollowing: number;
		userPopupTimeout: null | ReturnType<typeof setTimeout>;
		userJoinedPopupMessage: string;
		userLeftPopupMessage: string;
		followingChipTextUser: string;
		followingChipTextEditor: string;
		followingChipTooltipText: string;
		userAvatarAlt: string;
		dropdownId: string;
	} = {
		userLimitHeader: 6,
		userLimitHeaderWhenFollowing: 3,
		userPopupTimeout: null,
		userJoinedPopupMessage: _('{user} has joined'),
		userLeftPopupMessage: _('{user} has left'),
		followingChipTextUser: _('Following {user}'),
		followingChipTextEditor: _('Following the editor'),
		followingChipTooltipText: _('Stop following'),
		userAvatarAlt: _('Avatar for {user}'),
		dropdownId: 'userlist',
	};

	users: Map<number, User> = new Map();

	viewsAreJoining: boolean = false;

	joinedViews: Set<number> = new Set();

	onAdd(map: any) {
		this.map = map;

		map.on('viewinfo', this.onViewInfo, this);
		map.on('addview', this.onAddView, this);
		map.on('removeview', this.onRemoveView, this);
		map.on('updateviewparked', this.onUpdateViewParked, this);
		map.on('updateviewreadonly', this.onUpdateViewReadOnly, this);
		map.on('deselectuser', this.deselectUser, this);

		const userListElement = document.getElementById('userListSummaryButton');
		userListElement.setAttribute('aria-label', _('User List Summary'));
		userListElement.setAttribute('aria-haspopup', 'menu');
		userListElement.setAttribute('aria-expanded', 'false');
		userListElement.setAttribute('aria-controls', 'userlist-dropdown');
		(userListElement as any)._onDropDown = (open: boolean) => {
			userListElement.setAttribute('aria-expanded', String(open));
		};
		userListElement.addEventListener('animationend', (e: AnimationEvent) => {
			app.layoutingService.appendLayoutingTask(() => {
				(e.target as HTMLElement).classList.remove('joining');
			});
		});

		this.registerHeaderAvatarEvents();
	}

	selectUser(viewId: number) {
		const user = this.users.get(viewId);

		if (user === undefined) {
			console.debug("User doesn't exist: " + viewId);
			return;
		}

		this.renderAll();
	}

	getFollowedUser(): undefined | [number, User] {
		const followedId = app.getFollowedViewId();
		const myViewId =
			this.map && this.map._docLayer && this.map._docLayer._viewId;

		if (
			myViewId === followedId ||
			followedId === -1 ||
			!app.isFollowingUser()
		) {
			return undefined;
		}

		const followedUser = this.users.get(followedId);

		if (followedUser === undefined) {
			return undefined;
		}

		return [followedId, followedUser];
	}

	unfollowAll() {
		app.setFollowingOff();
	}

	followUser(viewId: number, instantJump: boolean = true) {
		// The view of a linked document sits wherever it last read, so it is not followed.
		if (this.users.get(viewId)?.remoteLink) return;

		const myViewId = this.map._docLayer._viewId;
		const followingViewId = app.getFollowedViewId();
		const followMyself = viewId === myViewId;

		if (followingViewId === viewId) return;

		app.setFollowingUser(viewId);

		if (followMyself) {
			this.map._setFollowing(true, myViewId, instantJump);
		} else if (viewId !== -1) {
			this.map._setFollowing(true, viewId, instantJump);
		} else {
			this.unfollowAll();
			this.map._setFollowing(false, -1);
		}

		this.selectUser(viewId);
	}

	createAvatar(
		cachedElement: HTMLImageElement | undefined,
		viewId: number,
		username: string,
		extraInfo: UserExtraInfo,
		color: string,
		zIndex?: number | 'auto',
	) {
		if (zIndex === undefined) {
			zIndex = 'auto';
		}

		let img = cachedElement;

		if (img === undefined) {
			img = window.L.DomUtil.create('img', 'avatar-img') as HTMLImageElement;
			app.LOUtil.preventDrag(img);
		}

		app.LOUtil.setUserImage(img, this.map, viewId);

		img.alt = this.options.userAvatarAlt.replace('{user}', username);

		img.style.zIndex = zIndex.toString();
		img.style.borderColor = color;
		img.style.backgroundColor = 'var(--color-background-lighter)';

		img.setAttribute('data-view-id', viewId.toString());

		return img;
	}

	openDropdown() {
		const userListSummary = document.getElementById(
			'userListSummaryBackground',
		);
		const userListPopover = JSDialog.GetDropdown(this.options.dropdownId);
		// checking case ''(empty string) is because when element loads first time it does not have any inline display style
		const canShowDropdown =
			!userListPopover &&
			userListSummary &&
			userListSummary.style.display !== 'none';
		if (canShowDropdown) {
			JSDialog.OpenDropdown(
				this.options.dropdownId,
				document.getElementById('userListSummaryButton'),
				JSDialog.MenuDefinitions.get('UsersListMenu'),
			);
		} else {
			app.console.debug('UserList: already opened');
		}
	}

	registerHeaderAvatarEvents() {
		document.getElementById('userListSummaryButton').addEventListener(
			'click',
			function (e: MouseEvent) {
				e.stopPropagation();
				this.openDropdown();
			}.bind(this),
		);
	}

	hideUserList() {
		return (
			window.ThisIsAnApp ||
			(this.map['wopi'].HideUserList !== null &&
				this.map['wopi'].HideUserList !== undefined &&
				$.inArray('true', this.map['wopi'].HideUserList) >= 0) ||
			(window.mode.phoneView() &&
				$.inArray('mobile', this.map['wopi'].HideUserList) >= 0) ||
			(window.mode.tabletView() &&
				$.inArray('tablet', this.map['wopi'].HideUserList) >= 0) ||
			(window.mode.desktopView() &&
				$.inArray('desktop', this.map['wopi'].HideUserList) >= 0)
		);
	}

	getSortedUsers(): Generator<[number, User], undefined, undefined> {
		return function* (
			this: UserList,
		): Generator<[number, User], undefined, undefined> {
			const self = this.users.get(this.map._docLayer._viewId);

			if (this.users.get(this.map._docLayer._viewId) === undefined) {
				return;
			}

			// The list has one row per user. A user who opened the document more
			// than once has a view for every connection, and the first of those
			// views to come up here stands for all of them. A view without a user
			// id keeps a row of its own.
			const listedUserIds = new Set<string>();
			const claimsTheRow = (user: User): boolean => {
				if (!user.userId) {
					return true;
				}

				if (listedUserIds.has(user.userId)) {
					return false;
				}

				listedUserIds.add(user.userId);
				return true;
			};

			// Our own row is always there, so it takes the row of our user before
			// the other views are looked at.
			claimsTheRow(self);

			const followedUser = this.getFollowedUser();

			if (followedUser !== undefined && claimsTheRow(followedUser[1])) {
				yield followedUser;
			}

			yield [this.map._docLayer._viewId, self];

			const readonlyUsers: [number, User][] = [];

			for (const [viewId, user] of Array.from(this.users.entries()).reverse()) {
				const isSelf = viewId === this.map._docLayer._viewId;
				const isFollowed =
					followedUser !== undefined && viewId === followedUser[0];
				if (isSelf || isFollowed || user.remoteLink) {
					continue;
				}

				if (!claimsTheRow(user)) {
					continue;
				}

				if (user.readonly) {
					readonlyUsers.push([viewId, user]);
					continue;
				}

				yield [viewId, user];
			}

			yield* readonlyUsers;
		}.bind(this)();
	}

	// Number of rows of people the list shows: one per user behind the open
	// views, plus one for every view that came without a user id. The views of
	// linked documents are not people and are not counted.
	getListedUserCount(): number {
		const listedUserIds = new Set<string>();
		let count = 0;

		for (const user of this.users.values()) {
			if (user.remoteLink) {
				continue;
			} else if (!user.userId) {
				count++;
			} else if (!listedUserIds.has(user.userId)) {
				listedUserIds.add(user.userId);
				count++;
			}
		}

		return count;
	}

	// The names of the users who have a presentation open that links to this
	// document, once per user, in the order their views came. A view without a
	// user id names a user of its own.
	getLinkedViewUsers(): string[] {
		const users = new Map<string, string>();

		for (const [viewId, user] of this.users) {
			if (!user.remoteLink) {
				continue;
			}

			const key = user.userId ? 'user:' + user.userId : 'view:' + viewId;
			if (!users.has(key)) {
				users.set(key, user.username);
			}
		}

		return Array.from(users.values());
	}

	// Any view the given user looks through, or undefined when the user has none
	// left. The view of a linked document is not one.
	getViewOfUser(userId: string): number | undefined {
		if (!userId) {
			return undefined;
		}

		for (const [viewId, user] of this.users) {
			if (user.userId === userId && !user.remoteLink) {
				return viewId;
			}
		}

		return undefined;
	}

	// Following is by user rather than by connection: when the followed user
	// acts in another of their views, that view takes over the following and the
	// screen goes to what they are doing there.
	moveFollowingToActiveView(viewId: number) {
		if (!app.isFollowingUser() || !this.map || !this.map._docLayer) {
			return;
		}

		const followedViewId = app.getFollowedViewId();

		// Following our own view means the screen stays with our own cursor, so
		// another view of ours never takes it over.
		if (
			followedViewId === viewId ||
			followedViewId === this.map._docLayer._viewId
		) {
			return;
		}

		const followed = this.users.get(followedViewId);
		const acting = this.users.get(viewId);

		if (followed === undefined || acting === undefined) {
			return;
		}

		if (
			acting.remoteLink ||
			!acting.userId ||
			acting.userId !== followed.userId
		) {
			return;
		}

		// Following without a jump of its own: the screen goes to the new view
		// when its cursor arrives.
		this.map._setFollowing(true, viewId, false);
		this.renderAll();
	}

	renderHeaderAvatars() {
		const userListElementBackground = document.getElementById(
			'userListSummaryBackground',
		);
		const userListElement = document.getElementById('userListSummaryButton');

		const sortedUsers = Array.from(this.getSortedUsers());
		const joinedViews = this.joinedViews;
		this.joinedViews = new Set();

		// The list opens while anyone else, or any linked document, reads the
		// document.
		if (
			window.mode.phoneView() ||
			this.hideUserList() ||
			(sortedUsers.length === 1 && this.getLinkedViewUsers().length === 0)
		) {
			userListElement.removeAttribute('accesskey');
			userListElementBackground.style.display = 'none';
			return;
		}

		let displayCount: number;

		if (this.getFollowedUser() === undefined && !app.isFollowingEditor()) {
			displayCount = this.options.userLimitHeader;
		} else {
			displayCount = this.options.userLimitHeaderWhenFollowing;
		}

		const avatarUsers = sortedUsers.slice(0, displayCount);
		const followed = this.getFollowedUser();

		userListElement.setAttribute('accesskey', 'UP');

		userListElement.replaceChildren(
			...avatarUsers.map(([viewId, user], index) => {
				const img = this.createAvatar(
					user.cachedHeaderAvatar,
					viewId,
					user.username,
					user.extraInfo,
					user.color,
					displayCount - index,
				);
				user.cachedHeaderAvatar = img;
				img.classList.toggle('parked', this.isUserParked(user));

				if (followed !== undefined && followed[0] === viewId) {
					img.classList.add('following');
				} else {
					img.classList.remove('following');
				}

				img.classList.toggle('joining', joinedViews.has(viewId));

				return img;
			}),
		);

		userListElementBackground.style.display = 'block';
	}

	updateUserListCount() {
		const count = this.getListedUserCount();
		const linked = this.getLinkedViewUsers().length;

		if (this.map.mobileTopBar) {
			if (!this.hideUserList() && (count > 1 || linked > 0))
				this.map.mobileTopBar.showItem('userlist', true);
			else this.map.mobileTopBar.showItem('userlist', false);
		}
	}

	deselectUser(e: UserEvent) {
		const user = this.users.get(e.viewId);

		if (user === undefined) {
			console.debug("User doesn't exist: " + e.viewId);
			return;
		}

		this.renderAll();
	}

	onViewInfo() {
		this.viewsAreJoining = this.users.has(this.map._docLayer._viewId);
	}

	onAddView(e: UserEvent) {
		let color;
		let username;
		let you;

		const firstViewOfUser = this.getViewOfUser(e.userId) === undefined;

		if (e.viewId === this.map._docLayer._viewId) {
			username = _('You');
			color = 'var(--color-main-text)';
			you = true;
		} else {
			username = e.username;
			color = app.LOUtil.rgbToHex(this.map.getViewColor(e.viewId));
			you = false;
		}

		this.users.set(e.viewId, {
			you: you,
			userId: e.userId,
			username: username,
			extraInfo: e.extraInfo,
			color: color,
			readonly: e.readonly,
			parked: e.parked,
			remoteLink: e.remoteLink,
		});

		// A user who is already in the list opened one more connection, which
		// joins the row they already have. A linked document is no one joining.
		if (firstViewOfUser && !e.remoteLink) {
			this.showJoinLeaveMessage('join', e.viewId, username, color);

			if (this.viewsAreJoining) {
				this.joinedViews.add(e.viewId);
			}
		}

		this.renderAll();
	}

	// The server keeps the view of a dropped connection for a while so its
	// browser can come back to it. The row stays, and shows the user as away.
	onUpdateViewParked(e: ViewParkedEvent) {
		const user = this.users.get(e.viewId);
		if (user === undefined) {
			return;
		}

		user.parked = e.parked;
		this.renderAll();
	}

	// A view that opened read-only becomes editable, for example in a hybrid PDF.
	onUpdateViewReadOnly(e: ViewReadOnlyEvent) {
		const user = this.users.get(e.viewId);
		if (user === undefined) {
			return;
		}

		user.readonly = e.readonly;
		this.renderAll();
	}

	// A row stands for a user, who may have several views. The user is away
	// only when every one of those views is parked. The view of a linked
	// document does not keep the user here.
	isUserParked(user: User): boolean {
		if (!user.userId) {
			return user.parked;
		}

		for (const other of this.users.values()) {
			if (other.userId === user.userId && !other.parked && !other.remoteLink) {
				return false;
			}
		}

		return true;
	}

	onRemoveView(e: UserEvent) {
		const user = this.users.get(e.viewId);
		this.users.delete(e.viewId);

		const remainingViewId =
			user !== undefined ? this.getViewOfUser(user.userId) : undefined;

		if (e.viewId === app.getFollowedViewId()) {
			// Following a user moves to another connection of that same user when
			// one is left. Following the editor holds a role rather than a person,
			// so a closed view ends it.
			if (app.isFollowingUser() && remainingViewId !== undefined) {
				this.map._setFollowing(true, remainingViewId, false);
			} else {
				this.unfollowAll();
			}
		}

		if (
			user !== undefined &&
			!user.remoteLink &&
			remainingViewId === undefined
		) {
			this.showJoinLeaveMessage('leave', e.viewId, user.username, user.color);
		}

		this.renderAll();
	}

	renderAll() {
		this.updateUserListCount();
		this.renderHeaderAvatars();
		const popoverElement = document.getElementById(
			JSDialog.CreateDropdownEntriesId(this.options.dropdownId),
		);
		if (popoverElement) this.renderHeaderAvatarPopover(popoverElement);
		this.renderFollowingChip();
	}

	showTooltip(text: string) {
		const userList = $('#userListHeader');
		if (userList) {
			userList.get(0).title = text;
			userList.tooltip({
				content: text,
			});
			// The page has a live region of its own for these messages, so the one
			// that the tooltip widget adds goes away and each is read once.
			(userList.tooltip('instance') as any).liveRegion?.remove();
			userList.tooltip('enable');
			userList.tooltip('open');
		}
	}

	hideTooltip() {
		const userList = $('#userListHeader');
		if (userList) {
			userList.get(0).title = undefined;
			userList.tooltip('option', 'disabled', true);
		}
	}

	// The region is in the page from the start, because a screen reader reads only
	// what changes in a live region that it already knows.
	writeLiveRegion(text: string) {
		const region = document.getElementById('user-list-live-region');
		if (region) region.textContent = text;
	}

	showJoinLeaveMessage(
		type: 'join' | 'leave',
		viewId: number,
		username: string, // As the user no longer exists when we are showing a leave message, we can't get this from the viewId
		_color: string /* TODO: make this display in user colors */,
	) {
		let message;

		if (viewId === this.map._docLayer._viewId) {
			return;
		}

		if (type === 'join') {
			message = this.options.userJoinedPopupMessage.replace('{user}', username);
		} else {
			message = this.options.userLeftPopupMessage.replace('{user}', username);
		}

		const sanitizer = document.createElement('div');
		sanitizer.innerText = message;

		this.showTooltip(sanitizer.innerHTML);
		this.writeLiveRegion(message);

		clearTimeout(this.options.userPopupTimeout);
		this.options.userPopupTimeout = setTimeout(() => {
			this.hideTooltip();
			this.writeLiveRegion('');
		}, 3000);
	}

	// The row that carries the focus back after the popover is rebuilt: the row
	// of the same user, or the row of the same view when the user has no id. A
	// user id comes from the integration and can hold any character, so the rows
	// are compared one by one instead of through a selector.
	findRowToRefocus(
		popoverElement: Element,
		userId: string | null,
		viewId: string | null,
	): HTMLElement | null {
		if (userId === null && viewId === null) {
			return null;
		}

		const rows = Array.from(
			popoverElement.querySelectorAll('.user-list-item'),
		) as HTMLElement[];

		if (userId !== null) {
			const sameUser = rows.find(
				(row) => row.getAttribute('data-user-id') === userId,
			);
			if (sameUser) {
				return sameUser;
			}
		}

		if (viewId !== null) {
			const sameView = rows.find(
				(row) => row.getAttribute('data-view-id') === viewId,
			);
			if (sameView) {
				return sameView;
			}
		}

		return null;
	}

	renderHeaderAvatarPopover(popoverElement: Element) {
		// Popover rendering
		const focusedInside =
			(
				document.activeElement &&
				popoverElement.contains(document.activeElement)
			) ?
				(document.activeElement as HTMLElement)
			:	null;
		const activeViewId = focusedInside?.getAttribute('data-view-id') ?? null;
		// A row stands for a user, and the view id it carries is the one of that
		// user's view the row was built from, which changes when the following
		// moves to another of their views. The user id names the same row again.
		const activeUserId = focusedInside?.getAttribute('data-user-id') ?? null;
		const focusedFollowEditor = focusedInside?.id === 'follow-editor';

		const users = Array.from(this.getSortedUsers());
		const linkedUsers = this.getLinkedViewUsers();

		const following = this.getFollowedUser();

		const userElements = users.map(([viewId, user], rowIndex) => {
			const userLabel = window.L.DomUtil.create('div', 'user-list-item--name');
			userLabel.innerText = user.username;

			const userFollowingLabel = window.L.DomUtil.create(
				'div',
				'user-list-item--following-label',
			);
			userFollowingLabel.innerText = _('Following');

			const userLabelContainer = window.L.DomUtil.create(
				'div',
				'user-list-item--name-container',
			);
			userLabelContainer.appendChild(userLabel);
			userLabelContainer.appendChild(userFollowingLabel);

			const listItem = window.L.DomUtil.create('div', 'user-list-item');
			listItem.setAttribute('data-view-id', viewId);
			if (user.userId) {
				listItem.setAttribute('data-user-id', user.userId);
			}
			listItem.setAttribute('role', 'button');
			listItem.setAttribute('tabindex', '0');
			// JSDialog.KeyboardGridNavigation reads row:col from `index` to move
			// focus on ArrowUp/ArrowDown - without it getRowColumn returns
			// [-1,-1] and arrows do nothing.
			listItem.setAttribute('index', rowIndex + ':0');

			if (this.isUserParked(user)) {
				listItem.classList.add('parked');
			}

			if (following !== undefined && viewId == following[0]) {
				$(listItem).addClass('selected-user');
			}

			const avatar = this.createAvatar(
				user.cachedUserListAvatar,
				viewId,
				user.username,
				user.extraInfo,
				user.color,
			);
			avatar.alt = '';
			avatar.setAttribute('aria-hidden', 'true');
			user.cachedUserListAvatar = avatar;

			listItem.appendChild(avatar);
			listItem.appendChild(userLabelContainer);
			const activate = () => {
				this.followUser(viewId);
				JSDialog.CloseDropdown(this.options.dropdownId);
			};
			listItem.addEventListener('click', activate);
			listItem.addEventListener('keydown', (e: KeyboardEvent) => {
				if (e.key === 'Enter' || e.key === ' ') {
					e.preventDefault();
					activate();
				}
			});

			return listItem;
		});

		const followEditorWrapper = window.L.DomUtil.create('div', '');
		followEditorWrapper.id = 'follow-editor';
		followEditorWrapper.setAttribute('role', 'checkbox');
		followEditorWrapper.setAttribute('tabindex', '0');
		// The rows of the people come first, then the rows of the linked
		// presentations, then this checkbox.
		followEditorWrapper.setAttribute(
			'index',
			users.length + linkedUsers.length + ':0',
		);
		followEditorWrapper.setAttribute(
			'aria-label',
			_('Always follow the editor'),
		);
		followEditorWrapper.setAttribute(
			'aria-checked',
			String(app.isFollowingEditor()),
		);

		const followEditorCheckbox = window.L.DomUtil.create(
			'input',
			'follow-editor-checkbox jsdialog ui-checkbox',
			followEditorWrapper,
		);
		followEditorCheckbox.id = 'follow-editor-checkbox';
		followEditorCheckbox.setAttribute('type', 'checkbox');
		followEditorCheckbox.setAttribute('tabindex', '-1');
		followEditorCheckbox.setAttribute('aria-hidden', 'true');
		followEditorCheckbox.onchange = (event: Event) => {
			window.editorUpdate(event);
			this.renderAll();
		};
		(followEditorCheckbox as HTMLInputElement).checked =
			app.isFollowingEditor();

		followEditorWrapper.addEventListener('keydown', (e: KeyboardEvent) => {
			if (e.key === ' ' || e.key === 'Enter') {
				e.preventDefault();
				(followEditorCheckbox as HTMLInputElement).click();
			}
		});

		const followEditorCheckboxLabel = window.L.DomUtil.create(
			'label',
			'follow-editor-label',
			followEditorWrapper,
		);
		followEditorCheckboxLabel.innerText = _('Always follow the editor');
		followEditorCheckboxLabel.setAttribute('for', 'follow-editor-checkbox');
		followEditorCheckboxLabel.setAttribute('aria-hidden', 'true');

		const linkedList =
			linkedUsers.length > 0 ?
				[buildLinkedViewList(linkedUsers, users.length, this.map)]
			:	[];

		popoverElement.replaceChildren(
			...userElements,
			...linkedList,
			followEditorWrapper,
		);

		const restored = this.findRowToRefocus(
			popoverElement,
			activeUserId,
			activeViewId,
		);

		if (restored) {
			restored.focus();
		} else if (focusedFollowEditor) {
			followEditorWrapper.focus();
		}
	}

	renderFollowingChip() {
		const followingChipBackground = document.getElementById(
			'followingChipBackground',
		);
		const followingChip = document.getElementById('followingChip');

		const following = this.getFollowedUser();

		if (following === undefined && !app.isFollowingEditor()) {
			followingChipBackground.style.display = 'none';
			return;
		}

		const topAvatarZIndex = this.options.userLimitHeaderWhenFollowing;

		if (app.isFollowingEditor()) {
			followingChip.innerText = this.options.followingChipTextEditor;
			followingChip.style.borderColor = 'var(--color-main-text)';
		} else {
			followingChip.innerText = this.options.followingChipTextUser.replace(
				'{user}',
				following[1].username,
			);
			followingChip.style.borderColor = following[1].color;
		}

		followingChip.onclick = () => {
			this.unfollowAll();
			this.renderAll();
		};

		followingChip.title = this.options.followingChipTooltipText;
		$(followingChip).tooltip();

		followingChipBackground.style.display = 'block';
		followingChipBackground.style.zIndex = topAvatarZIndex.toString();
	}
}

window.L.control.userList = function () {
	return new UserList();
};

window.L.control.createUserListWidget = function () {
	// TODO: this is not interactive
	const userlistElement = window.L.DomUtil.create('div');
	app.map.userList.renderHeaderAvatarPopover(userlistElement);
	return userlistElement;
};
