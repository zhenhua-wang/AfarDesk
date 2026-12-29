// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.graphics.Color;
import android.os.Build;
import android.text.*;
import android.view.*;
import android.view.inputmethod.*;
import android.widget.*;
import static android.view.ViewGroup.LayoutParams.*;

/** A real Android editor keeps pre-edit text and candidate selection on the phone. */
final class RemoteKeyboard extends LinearLayout {
    // Linux evdev codes. The host emits both halves of each stroke.
    private static final int ESC = 1, BACKSPACE = 14, TAB = 15, ENTER = 28,
            HOME = 102, UP = 103, LEFT = 105, RIGHT = 106, END = 107, DOWN = 108, DELETE = 111;
    private static final int LABEL = 0xffd8e2f4;
    private final Ui ui;
    private final Connection link;
    private final Editor editor;
    private final TextView mode;
    private final ImageView send;
    private boolean draft;
    private final Runnable commit = this::commitIfReady;

    RemoteKeyboard(Ui ui, Connection link, Runnable close) {
        super(ui.app);
        this.ui = ui;
        this.link = link;
        setOrientation(VERTICAL);
        setBackgroundColor(0xff111826);
        setPadding(ui.dp(6), 0, ui.dp(6), ui.dp(4));

        LinearLayout row = ui.row();
        mode = label(ui.str(R.string.live), ui.str(R.string.switch_draft), v -> {
            toggleDraft();
            showIme();
        });
        mode.setMinWidth(ui.dp(56));
        row.addView(mode, WRAP_CONTENT, ui.dp(48));
        editor = new Editor();
        row.addView(editor, new LayoutParams(0, ui.dp(44), 1));
        send = ui.iconButton(R.drawable.ic_send, ui.str(R.string.send_text), Color.WHITE, 0xff3967e8, v -> {
            flush();
            showIme();
        });
        row.addView(send, ui.dp(48), ui.dp(48));
        row.addView(ui.iconButton(R.drawable.ic_close, ui.str(R.string.hide_keyboard), LABEL, Color.TRANSPARENT,
                v -> close.run()), ui.dp(48), ui.dp(48));
        addView(row);

        HorizontalScrollView scroll = new HorizontalScrollView(ui.app);
        scroll.setHorizontalScrollBarEnabled(false);
        scroll.setFillViewport(true);
        LinearLayout keys = ui.row();
        shortcut(keys, "Esc", ESC);
        shortcut(keys, "Tab", TAB);
        shortcut(keys, "←", LEFT);
        shortcut(keys, "→", RIGHT);
        shortcut(keys, ui.str(R.string.backspace), BACKSPACE);
        shortcut(keys, ui.str(R.string.enter), ENTER);
        shortcut(keys, "↑", UP);
        shortcut(keys, "↓", DOWN);
        shortcut(keys, "Del", DELETE);
        shortcut(keys, "Home", HOME);
        shortcut(keys, "End", END);
        scroll.addView(keys);
        addView(scroll, MATCH_PARENT, ui.dp(48));
        updateMode();
    }

    private TextView label(String name, String description, OnClickListener click) {
        TextView view = ui.text(name, 14, LABEL, true);
        view.setGravity(Gravity.CENTER);
        view.setMaxLines(1);
        view.setContentDescription(description);
        ui.click(view, 12, click);
        return view;
    }

    private void shortcut(LinearLayout keys, String name, int code) {
        TextView button = label(name, name, v -> key(code));
        button.setBackground(new android.graphics.drawable.InsetDrawable(ui.round(0xff202c40, 10), ui.dp(3)));
        button.setPadding(ui.dp(10), 0, ui.dp(10), 0);
        button.setMinWidth(ui.dp(52));
        keys.addView(button, new LayoutParams(WRAP_CONTENT, MATCH_PARENT, 1));
    }

    private void updateMode() {
        mode.setText(draft ? R.string.draft : R.string.live);
        mode.setTextColor(draft ? 0xffa9c4ff : LABEL);
        mode.setContentDescription(ui.str(draft ? R.string.switch_live : R.string.switch_draft));
        editor.setHint(link.pasteAvailable() ? (draft ? R.string.draft_clipboard : R.string.live_clipboard) :
                (draft ? R.string.draft_hint : R.string.live_hint));
        send.setVisibility(draft ? VISIBLE : GONE);
    }

    private void toggleDraft() {
        if (draft && editor.length() != 0) {
            Toast.makeText(getContext(), R.string.draft_pending, Toast.LENGTH_SHORT).show();
            return;
        }
        draft = !draft;
        updateMode();
    }

    void showIme() {
        editor.requestFocus();
        editor.post(() -> {
            if (!editor.isShown() || !editor.hasFocus()) return;
            if (Build.VERSION.SDK_INT >= 30 && editor.getWindowInsetsController() != null)
                editor.getWindowInsetsController().show(WindowInsets.Type.ime());
            else getContext().getSystemService(InputMethodManager.class).showSoftInput(editor, 0);
        });
    }

    void hideIme() {
        editor.removeCallbacks(commit);
        editor.clearFocus();
        editor.getText().clear();
        getContext().getSystemService(InputMethodManager.class).hideSoftInputFromWindow(editor.getWindowToken(), 0);
    }

    private void commitIfReady() {
        if (!draft && editor.isShown() && editor.hasFocus() &&
                BaseInputConnection.getComposingSpanStart(editor.getText()) < 0) flush();
    }

    private void flush() {
        if (!editor.isShown() || editor.length() == 0) return;
        String value = editor.getText().toString().replaceAll("[\\p{Cc}\\p{Zl}\\p{Zp}]+", " ");
        if (link.text(value)) editor.getText().clear();
        else {
            draft = true;
            updateMode();
            Toast.makeText(getContext(), R.string.text_failed, Toast.LENGTH_SHORT).show();
        }
    }

    private void key(int code) {
        if (!isShown()) return;
        if (!link.key(code)) Toast.makeText(getContext(), R.string.key_failed, Toast.LENGTH_SHORT).show();
    }

    private final class Editor extends EditText {
        Editor() {
            super(ui.app);
            setSingleLine();
            setTextSize(15);
            setTextColor(Color.WHITE);
            setHintTextColor(0xff9babca);
            setPadding(ui.dp(13), 0, ui.dp(10), 0);
            setBackground(ui.round(0xff202c40, 13));
            setSaveEnabled(false);
            setImportantForAutofill(IMPORTANT_FOR_AUTOFILL_NO);
            setInputType(InputType.TYPE_CLASS_TEXT);
            setImeOptions(EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_FLAG_NO_EXTRACT_UI |
                    EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING | EditorInfo.IME_ACTION_SEND);
            setFilters(new InputFilter[]{new InputFilter.LengthFilter(1024)});
            setOnEditorActionListener((view, action, event) -> {
                if (event == null || event.getAction() == KeyEvent.ACTION_DOWN) {
                    if (length() != 0) flush();
                    else if (!draft) key(ENTER);
                }
                return true;
            });
            addTextChangedListener(new TextWatcher() {
                public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
                public void onTextChanged(CharSequence s, int start, int before, int count) {}
                public void afterTextChanged(Editable s) {
                    removeCallbacks(commit);
                    if (s.length() > 0 && !draft) post(commit);
                }
            });
        }

        @Override public InputConnection onCreateInputConnection(EditorInfo info) {
            InputConnection base = super.onCreateInputConnection(info);
            if (base == null) return null;
            return new InputConnectionWrapper(base, false) {
                @Override public boolean finishComposingText() {
                    boolean done = super.finishComposingText();
                    post(commit);
                    return done;
                }

                @Override public boolean deleteSurroundingText(int before, int after) {
                    if (deleteRemote(before, after)) return true;
                    return super.deleteSurroundingText(before, after);
                }

                @Override public boolean deleteSurroundingTextInCodePoints(int before, int after) {
                    if (deleteRemote(before, after)) return true;
                    return super.deleteSurroundingTextInCodePoints(before, after);
                }
            };
        }

        private boolean deleteRemote(int before, int after) {
            if (draft || length() != 0 || before + after != 1) return false;
            key(before == 1 ? BACKSPACE : DELETE);
            return true;
        }

        @Override public boolean onKeyDown(int code, KeyEvent event) {
            if (!draft && length() == 0) {
                switch (code) {
                    case KeyEvent.KEYCODE_DEL: key(BACKSPACE); return true;
                    case KeyEvent.KEYCODE_FORWARD_DEL: key(DELETE); return true;
                    case KeyEvent.KEYCODE_DPAD_LEFT: key(LEFT); return true;
                    case KeyEvent.KEYCODE_DPAD_RIGHT: key(RIGHT); return true;
                    case KeyEvent.KEYCODE_DPAD_UP: key(UP); return true;
                    case KeyEvent.KEYCODE_DPAD_DOWN: key(DOWN); return true;
                    case KeyEvent.KEYCODE_TAB: key(TAB); return true;
                    case KeyEvent.KEYCODE_ESCAPE: key(ESC); return true;
                }
            }
            return super.onKeyDown(code, event);
        }
    }
}
