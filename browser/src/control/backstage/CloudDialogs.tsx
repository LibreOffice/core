// @ts-strict-ignore -*- Mode: JavaScript; js-indent-level: 8; fill-column: 100 -*-

/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
/* global _ */

/*
 * Modal dialogs for the cloud-provider flow: add/edit, the post-add success dialog, the remove
 * confirmation, and the message that an account is in use. Each function returns the overlay
 * element; the caller appends it and calls .remove() to dismiss.
 * Also exports the custom kind dropdown widget.
 */

namespace BackstageTemplates {
  /** Generic modal frame. Use as a JSX component. */
  export interface ModalProps {
    titleId: string;
    title: string;
    onDismiss: () => void;
    children?: any;
  }

  export function modalShell(props: ModalProps): HTMLElement {
    return (
      <div
        class="backstage-modal-overlay"
        ref={(el: HTMLElement) => {
          if (el) (el as any).onDismiss = props.onDismiss;
        }}
        onClick={(e: Event) => {
          if (e.target === e.currentTarget) props.onDismiss();
        }}
      >
        <div
          class="backstage-modal"
          role="dialog"
          aria-modal="true"
          aria-labelledby={props.titleId}
        >
          <h2 class="backstage-modal-title" id={props.titleId}>
            {props.title}
          </h2>
          {props.children}
        </div>
      </div>
    );
  }

  /** The Cancel and Remove buttons of a removal dialog. Cancel has the focus when it opens. */
  export interface RemoveActionsProps {
    onCancel: () => void;
    onConfirm: () => void;
  }

  export function removeActions(props: RemoveActionsProps): HTMLElement {
    let cancelButton: HTMLButtonElement;
    setTimeout(() => cancelButton?.focus(), 0);
    return (
      <div class="backstage-modal-actions">
        <button
          type="button"
          class="button backstage-modal-cancel"
          onClick={props.onCancel}
          ref={(element: HTMLButtonElement) => {
            cancelButton = element;
          }}
        >
          {_('Cancel')}
        </button>
        <button
          type="button"
          class="button button-danger"
          onClick={props.onConfirm}
        >
          {_('Remove')}
        </button>
      </div>
    );
  }

  // ---- Add / Edit dialog ----

  export interface AddCloudDialogProps {
    isEdit: boolean;
    // null for a new account, which starts on the first service on offer.
    initialKind: CloudProviderKind | null;
    initialDomain: string;
    initialName: string;
    onCancel: () => void;
    onSubmit: (kind: CloudProviderKind, name: string, domain: string) => void;
    onDelete?: () => void;
  }

  function isWebAddress(text: string): boolean {
    let url: URL;
    try {
      url = new URL(text);
    } catch {
      return false;
    }

    const isWebScheme = url.protocol === 'https:' || url.protocol === 'http:';
    const hasUserInfo = url.username !== '' || url.password !== '';
    const isAscii = [...text].every((char) => char.charCodeAt(0) < 128);

    return isWebScheme && !hasUserInfo && isAscii;
  }

  export function addCloudDialog(props: AddCloudDialogProps): HTMLElement {
    let domainInput: HTMLInputElement;
    let domainError: HTMLElement;
    let nameInput: HTMLInputElement;
    const dropdown = kindDropdown(
      props.initialKind,
      'backstage-add-cloud-type-label',
    );

    const submit = (e: Event) => {
      e.preventDefault();
      let domain = domainInput.value.trim();
      // An address without a scheme, such as "localhost:8080", gets https:// in front:
      if (domain && !/^[a-z][a-z0-9+.-]*:\/\//i.test(domain)) {
        domain = 'https://' + domain;
        domainInput.value = domain;
      }

      const name = nameInput.value.trim();
      if (!domain) {
        domainInput.focus();
        return;
      }

      if (!isWebAddress(domain)) {
        const example = 'https://cloud.example.com';
        const message = _('Enter a web address, such as %1.');
        domainError.textContent = message.replace('%1', example);
        domainInput.focus();
        return;
      }

      domainError.textContent = '';

      if (!name) {
        nameInput.focus();
        return;
      }
      props.onSubmit(dropdown.getValue(), name, domain);
    };

    const overlay = modalShell({
      titleId: 'backstage-add-cloud-title',
      title: props.isEdit ? _('Edit account') : _('Add new account'),
      onDismiss: props.onCancel,
      children: (
        <form class="backstage-modal-form" novalidate onSubmit={submit}>
          <div class="backstage-modal-field">
            <span
              class="backstage-modal-field-label"
              id="backstage-add-cloud-type-label"
            >
              {_('Type')}
            </span>
            {dropdown.element}
          </div>
          <label class="backstage-modal-field">
            <span class="backstage-modal-field-label">{_('Server URL')}</span>
            <input
              class="backstage-modal-input ui-edit"
              type="text"
              required
              placeholder={_('Enter server URL')}
              value={props.initialDomain}
              ref={(el: HTMLInputElement) => {
                domainInput = el;
              }}
            />
            <span
              class="backstage-modal-error"
              role="alert"
              ref={(element: HTMLElement) => {
                domainError = element;
              }}
            />
          </label>
          <label class="backstage-modal-field">
            <span class="backstage-modal-field-label">{_('Display name')}</span>
            <input
              class="backstage-modal-input ui-edit"
              type="text"
              required
              maxlength="40"
              placeholder={_('Enter display name')}
              value={props.initialName}
              ref={(el: HTMLInputElement) => {
                nameInput = el;
              }}
            />
            <span class="backstage-modal-field-hint">
              {_('Name displayed in your cloud list (max. 40 characters).')}
            </span>
          </label>

          {props.isEdit && props.onDelete ?
            dangerSection(props.onDelete)
          : null}

          <div class="backstage-modal-actions">
            <button
              type="button"
              class="button backstage-modal-cancel"
              onClick={props.onCancel}
            >
              {_('Cancel')}
            </button>
            <button type="submit" class="button button-primary">
              {props.isEdit ? _('Save changes') : _('Add Account')}
            </button>
          </div>
        </form>
      ),
    });

    setTimeout(() => domainInput?.focus(), 0);
    return overlay;
  }

  function providerPreviewRow(props: {
    accountId: string;
    typeName: string;
    kind: CloudProviderKind;
    userName: string;
  }): HTMLElement {
    return (
      <div class="backstage-modal-provider-row" aria-hidden="true">
        {BackstageCloudKinds.accountIcon(
          props.accountId,
          props.kind,
          'backstage-modal-provider-row-icon',
        )}
        <div class="backstage-modal-provider-row-text">
          <span class="backstage-modal-provider-row-type">
            {props.typeName}
          </span>
          <span class="backstage-modal-provider-row-name">
            {props.userName}
          </span>
        </div>
      </div>
    );
  }

  function dangerSection(onDelete: () => void): HTMLElement {
    return (
      <div class="backstage-modal-danger-section">
        <div class="backstage-modal-danger-text">
          <h3 class="backstage-modal-danger-heading">{_('Remove account')}</h3>
          <span class="backstage-modal-danger-subtitle">
            {_('Disconnects this cloud')}
          </span>
        </div>
        <button
          type="button"
          class="button button-danger-outline"
          onClick={onDelete}
        >
          {_('Delete')}
        </button>
      </div>
    );
  }

  // ---- Cloud-added success dialog ----

  export interface CloudAddedDialogProps {
    typeName: string;
    kind: CloudProviderKind;
    userName: string;
    onClose: () => void;
    onOpen: () => void;
  }

  export function cloudAddedDialog(props: CloudAddedDialogProps): HTMLElement {
    let openBtn: HTMLButtonElement;
    const overlay = modalShell({
      titleId: 'backstage-cloud-added-title',
      title: _('New account successfully added'),
      onDismiss: props.onClose,
      children: (
        <>
          <p class="backstage-modal-subtitle">
            {_('You can now access your files from this cloud.')}
          </p>
          <div class="backstage-modal-preview">
            {openTile({
              label: props.typeName,
              icon: BackstageCloudKinds.icon(
                props.kind,
                'backstage-open-tile-icon',
              ),
              subtitle: props.userName,
              extraClass: 'is-cloud-provider is-preview',
              inert: true,
            })}
          </div>
          <div class="backstage-modal-actions">
            <button
              type="button"
              class="button backstage-modal-cancel"
              onClick={props.onClose}
            >
              {_('Close')}
            </button>
            <button
              type="button"
              class="button button-primary"
              onClick={props.onOpen}
              ref={(el: HTMLButtonElement) => {
                openBtn = el;
              }}
            >
              {_('Open Files')}
            </button>
          </div>
        </>
      ),
    });
    setTimeout(() => openBtn?.focus(), 0);
    return overlay;
  }

  // ---- Remove confirmation dialog ----

  export interface RemoveConfirmDialogProps {
    accountId: string;
    typeName: string;
    kind: CloudProviderKind;
    userName: string;
    onCancel: () => void;
    onConfirm: () => void;
  }

  export function removeConfirmDialog(
    props: RemoveConfirmDialogProps,
  ): HTMLElement {
    const overlay = modalShell({
      titleId: 'backstage-remove-confirm-title',
      title: _('Remove this account?'),
      onDismiss: props.onCancel,
      children: (
        <>
          <p class="backstage-modal-subtitle">
            {_("You'll be disconnected from this cloud account.")}
          </p>
          {providerPreviewRow({
            accountId: props.accountId,
            typeName: props.typeName,
            kind: props.kind,
            userName: props.userName,
          })}
          {removeActions({
            onCancel: props.onCancel,
            onConfirm: props.onConfirm,
          })}
        </>
      ),
    });
    return overlay;
  }

  // ---- Account in use dialog ----

  export interface AccountInUseDialogProps {
    message: string;
    onClose: () => void;
  }

  export function accountInUseDialog(
    props: AccountInUseDialogProps,
  ): HTMLElement {
    let okButton: HTMLButtonElement;
    const overlay = modalShell({
      titleId: 'backstage-account-in-use-title',
      title: _('Account in use'),
      onDismiss: props.onClose,
      children: (
        <>
          <p class="backstage-modal-subtitle">{props.message}</p>
          <div class="backstage-modal-actions">
            <button
              type="button"
              class="button button-primary"
              onClick={props.onClose}
              ref={(element: HTMLButtonElement) => {
                okButton = element;
              }}
            >
              {_('OK')}
            </button>
          </div>
        </>
      ),
    });
    setTimeout(() => okButton?.focus(), 0);
    return overlay;
  }

  // ---- Custom kind dropdown widget ----
  //
  // Returns the element plus a getValue() reader. State (selected value,
  // open/closed, click-outside listener) is encapsulated in this closure.

  export function kindDropdown(
    initialValue: CloudProviderKind | null,
    labelledBy?: string,
  ): { element: HTMLElement; getValue: () => CloudProviderKind } {
    // An account stored while another branding was in place names a service that is no
    // longer on offer. It reads as Other everywhere else, so editing it starts there too,
    // and saving keeps the type the user was shown. A new account starts on the first service.
    const startValue = (): CloudProviderKind =>
      initialValue === null ?
        BackstageCloudKinds.defaultKind()
      : BackstageCloudKinds.offeredKind(initialValue);
    let currentValue: CloudProviderKind = startValue();
    let hasUserChosen = false;
    let isOpen = false;
    let wrapperEl: HTMLElement;
    let listEl: HTMLElement;
    let toggleEl: HTMLButtonElement;
    let toggleLabelEl: HTMLElement;
    let toggleIconEl: HTMLElement;
    let optionEls: HTMLElement[] = [];

    const updateToggle = () => {
      toggleLabelEl.textContent = BackstageCloudKinds.label(currentValue);
      const icon = BackstageCloudKinds.icon(
        currentValue,
        'backstage-modal-dropdown-icon',
      );
      toggleIconEl.replaceWith(icon);
      toggleIconEl = icon;
    };

    const onDocMouseDown = (e: MouseEvent) => {
      if (isOpen && !wrapperEl.contains(e.target as Node)) close();
    };

    const open = () => {
      if (isOpen) return;
      isOpen = true;
      wrapperEl.classList.add('is-open');
      toggleEl.setAttribute('aria-expanded', 'true');
      document.addEventListener('mousedown', onDocMouseDown, true);
      const selected = optionEls.find(
        (el) => el.getAttribute('data-value') === currentValue,
      );
      selected?.focus();
    };

    const close = () => {
      if (!isOpen) return;
      isOpen = false;
      wrapperEl.classList.remove('is-open');
      toggleEl.setAttribute('aria-expanded', 'false');
      document.removeEventListener('mousedown', onDocMouseDown, true);
    };

    const select = (k: CloudProviderKind) => {
      currentValue = k;
      hasUserChosen = true;
      updateToggle();
      optionEls.forEach((el) =>
        el.setAttribute(
          'aria-selected',
          String(el.getAttribute('data-value') === currentValue),
        ),
      );
      close();
      toggleEl.focus();
    };

    const option = (k: BackstageCloudKinds.CloudKindEntry): HTMLElement => (
      <li
        class="backstage-modal-dropdown-option"
        role="option"
        data-value={k.kind}
        tabindex="0"
        aria-selected={String(k.kind === currentValue)}
        onClick={() => select(k.kind)}
        onKeydown={(e: KeyboardEvent) => {
          if (e.key === 'Enter' || e.key === ' ') {
            e.preventDefault();
            select(k.kind);
          }
        }}
      >
        {BackstageCloudKinds.icon(k.kind, 'backstage-modal-dropdown-icon')}
        <span>{k.label}</span>
      </li>
    );

    const fillList = () => {
      optionEls = BackstageCloudKinds.list().map(option);
      listEl.replaceChildren(...optionEls);
    };

    const element = (
      <div
        class="backstage-modal-dropdown"
        ref={(el: HTMLElement) => {
          wrapperEl = el;
        }}
        onKeydown={(e: KeyboardEvent) => {
          if (e.key === 'Escape' && isOpen) {
            e.preventDefault();
            e.stopPropagation();
            close();
            toggleEl.focus();
          }
        }}
      >
        <button
          type="button"
          class="backstage-modal-dropdown-toggle"
          aria-haspopup="listbox"
          aria-expanded="false"
          aria-labelledby={labelledBy}
          ref={(el: HTMLButtonElement) => {
            toggleEl = el;
          }}
          onClick={() => (isOpen ? close() : open())}
        >
          <span
            class="backstage-modal-dropdown-icon"
            aria-hidden="true"
            ref={(el: HTMLElement) => {
              toggleIconEl = el;
            }}
          />
          <span
            class="backstage-modal-dropdown-label"
            ref={(el: HTMLElement) => {
              toggleLabelEl = el;
            }}
          />
          <span class="backstage-modal-dropdown-arrow" aria-hidden="true">
            ▾
          </span>
        </button>
        <ul
          class="backstage-modal-dropdown-list"
          role="listbox"
          ref={(el: HTMLElement) => {
            listEl = el;
          }}
        />
      </div>
    );

    fillList();
    updateToggle();

    // A new list can arrive while the dialog is open. A kind that the user did not pick yet is
    // worked out again, so an edited account shows its own kind once that kind is listed, and a
    // new account moves to the first service.
    BackstageCloudKinds.refreshList().then((changed) => {
      if (!changed || !wrapperEl.isConnected) return;
      currentValue =
        hasUserChosen ?
          BackstageCloudKinds.offeredKind(currentValue)
        : startValue();
      fillList();
      updateToggle();
    });

    // While no list is known, the kind of an edited account cannot be checked against one. It
    // stays as it was stored unless the user picked a type.
    const keepsStoredKind = (): boolean =>
      initialValue !== null &&
      !hasUserChosen &&
      !BackstageCloudKinds.isListKnown();

    return {
      element,
      getValue: () => (keepsStoredKind() ? initialValue : currentValue),
    };
  }
}
