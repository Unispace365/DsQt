#ifndef DSDIFFLISTMODEL_H
#define DSDIFFLISTMODEL_H

#include <QAbstractListModel>
#include <QHash>
#include <QQmlEngine>
#include <QList>
#include <QString>
#include <QStringList>

#include <algorithm>

namespace dsqt::model {

/**
 * @brief Returns the key of every item, numbered so that repeated keys become unique.
 *
 * The first occurrence of a key is returned as it is; the second occurrence of "a" becomes "a" followed by U+001F and
 * "1", the third "a" U+001F "2", and so on. Matching the numbered keys of two lists pairs the n-th occurrence of a key in
 * one list with the n-th occurrence in the other. DiffListModel uses it to match rows; use it to match any two lists.
 *
 * @param items The items.
 * @param key Returns the key of an item: `QString key(const Item&)`.
 */
template <typename Item, typename KeyFn>
QStringList numberedKeys(const QList<Item>& items, KeyFn key) {
    QStringList         result;
    QHash<QString, int> seen;
    result.reserve(items.size());
    for (const Item& item : items) {
        const QString k = key(item);
        int&          n = seen[k];
        // The first occurrence keeps its key, so the common case of unique keys does not allocate new strings.
        result.append(n == 0 ? k : k + QChar(0x1F) + QString::number(n));
        ++n;
    }
    return result;
}

/**
 * @brief Base class for list models that are refreshed from a complete new list of items.
 *
 * Data sources such as Bridge deliver a complete new snapshot on every update, without saying what changed. Replacing
 * the model's contents (beginResetModel() / endResetModel()) would make every view destroy and recreate all of its
 * delegates: flicker, lost scroll positions and no transitions. applyDiff() instead compares the current rows with the
 * new rows by key, and emits the smallest set of remove, insert, move and dataChanged signals that turns one into the
 * other. Views then keep the delegates of unchanged rows and can animate the rest.
 *
 * Derived classes store their rows in a QList, implement rowCount(), data() and roleNames() as usual, and call
 * applyDiff() with the new list:
 *
 * @code
 * void SlideModel::setSlides(const QList<Slide>& slides) {
 *     applyDiff(m_slides, slides,
 *               [](const Slide& s) { return s.uid; },
 *               [](const Slide& a, const Slide& b) {
 *                   QList<int> roles;
 *                   if (a.title != b.title) roles << TitleRole;
 *                   return roles;
 *               });
 * }
 * @endcode
 *
 * Keys do not have to be unique. If a key appears more than once, the n-th occurrence in the current list is matched
 * with the n-th occurrence in the new list (see numberedKeys()). Unique keys, such as record uids, give the best results.
 *
 * Cost: working out the changes takes O(n log n) for n rows. Rows that move are moved one at a time, and only the rows
 * that must move: the longest run of rows that is already in the new order stays where it is. Every emitted signal
 * still costs the views something, so a complete reshuffle of a long list is more expensive than a small change.
 */
class DiffListModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS // Known to QML tooling as the base of derived models; not creatable.

  public:
    using QAbstractListModel::QAbstractListModel;

  protected:
    /**
     * @brief Brings @a items in line with @a next, emitting the model signals for every change.
     * @param items The model's current rows. Updated in place.
     * @param next The new rows.
     * @param key Returns the key of a row: `QString key(const Item&)`. Rows with the same key are the same row.
     * @param changedRoles Returns the roles whose value differs between the current and the new version of the same
     * row: `QList<int> changedRoles(const Item& current, const Item& next)`. An empty list means "unchanged".
     */
    template <typename Item, typename KeyFn, typename RolesFn>
    void applyDiff(QList<Item>& items, const QList<Item>& next, KeyFn key, RolesFn changedRoles);

  private:
    // Returns, for every value, whether it is part of a longest strictly increasing subsequence of `values`.
    static QList<bool> longestIncreasing(const QList<qsizetype>& values);

    // A Fenwick (binary indexed) tree: point updates and prefix sums in O(log n).
    class Counts {
      public:
        explicit Counts(qsizetype size)
            : m_tree(size + 1, 0) {}
        void add(qsizetype index, qsizetype delta) {
            for (++index; index < m_tree.size(); index += index & -index)
                m_tree[index] += delta;
        }
        // Sum of the counts at [0, index).
        qsizetype before(qsizetype index) const {
            qsizetype sum = 0;
            for (; index > 0; index -= index & -index)
                sum += m_tree[index];
            return sum;
        }

      private:
        QList<qsizetype> m_tree;
    };
};

// ---- Implementation -------------------------------------------------------------------------------------------------

inline QList<bool> DiffListModel::longestIncreasing(const QList<qsizetype>& values) {
    const qsizetype  n = values.size();
    QList<qsizetype> tails;       // tails[l]: index of the smallest last value of an increasing run of length l + 1.
    QList<qsizetype> previous(n); // previous[i]: index of the value before values[i] in its run, or -1.
    for (qsizetype i = 0; i < n; ++i) {
        const auto it = std::lower_bound(tails.begin(), tails.end(), values[i],
                                         [&values](qsizetype index, qsizetype value) { return values[index] < value; });
        previous[i]   = it == tails.begin() ? -1 : *(it - 1);
        if (it == tails.end())
            tails.append(i);
        else
            *it = i;
    }
    QList<bool> result(n, false);
    for (qsizetype i = tails.isEmpty() ? -1 : tails.last(); i >= 0; i = previous[i])
        result[i] = true;
    return result;
}

template <typename Item, typename KeyFn, typename RolesFn>
void DiffListModel::applyDiff(QList<Item>& items, const QList<Item>& next, KeyFn key, RolesFn changedRoles) {
    const QStringList nextKeys = numberedKeys(next, key);
    QStringList       keys     = numberedKeys(items, key);

    // Where every key ends up.
    QHash<QString, qsizetype> target;
    target.reserve(nextKeys.size());
    for (qsizetype i = 0; i < nextKeys.size(); ++i)
        target.insert(nextKeys[i], i);

    // 1. Remove the rows that are not in the new list. Back to front, one signal per contiguous range.
    for (qsizetype last = items.size() - 1; last >= 0;) {
        if (target.contains(keys[last])) {
            --last;
            continue;
        }
        qsizetype first = last;
        while (first > 0 && !target.contains(keys[first - 1]))
            --first;
        beginRemoveRows({}, int(first), int(last));
        items.remove(first, last - first + 1);
        keys.remove(first, last - first + 1);
        endRemoveRows();
        last = first - 1;
    }

    // 2. The rows that stay where they are: the longest run of remaining rows that is already in the new order.
    //    Every other remaining row will be moved.
    const qsizetype           remaining = keys.size();
    QHash<QString, qsizetype> slot; // Row of every remaining key, before anything moves.
    QList<qsizetype>          order;
    slot.reserve(remaining);
    order.reserve(remaining);
    for (qsizetype i = 0; i < remaining; ++i) {
        slot.insert(keys[i], i);
        order.append(target.value(keys[i]));
    }
    const QList<bool> staying = longestIncreasing(order);

    // 3. Walk the new list back to front, placing every row just before the row of next[i + 1] (the anchor).
    //
    //    Rows that have not been placed yet keep their original slot, in their original order. Placed rows (moved or
    //    inserted) always end up directly before the anchor, which is either a row in its original slot or the end of
    //    the list. So the list is a sequence of slots 0 .. remaining (the end), where each slot holds its original row
    //    (if it is still there), preceded by the rows that have been placed before it. Counting the rows per slot is
    //    enough to know every row number: rows before slot s = counts.before(s).
    Counts          counts(remaining + 1);
    QList<qsizetype> placedBefore(remaining + 1, 0); // Rows placed directly before each slot.
    for (qsizetype i = 0; i < remaining; ++i)
        counts.add(i, 1);

    qsizetype anchorSlot     = remaining; // The slot of the anchor: initially the end of the list.
    bool      anchorIsPlaced = false;     // Whether the anchor is a placed row (the first of its slot) or the slot's row.
    auto      anchorRow      = [&] {
        return counts.before(anchorSlot) + (anchorIsPlaced ? 0 : placedBefore[anchorSlot]);
    };

    for (qsizetype i = next.size() - 1; i >= 0;) {
        const auto it = slot.constFind(nextKeys[i]);

        if (it == slot.constEnd()) {
            // A run of new rows. Insert them in one go, just before the anchor.
            qsizetype first = i;
            while (first > 0 && !slot.contains(nextKeys[first - 1]))
                --first;
            const qsizetype count = i - first + 1;
            const qsizetype row   = anchorRow();

            beginInsertRows({}, int(row), int(row + count - 1));
            items.insert(row, count, next[first]);
            for (qsizetype j = 1; j < count; ++j)
                items[row + j] = next[first + j];
            endInsertRows();

            counts.add(anchorSlot, count);
            placedBefore[anchorSlot] += count;
            anchorIsPlaced = true;
            i              = first - 1;
            continue;
        }

        const qsizetype original = it.value();
        qsizetype       row      = counts.before(original) + placedBefore[original];
        const qsizetype anchor   = anchorRow();

        if (staying[original] || row + 1 == anchor) {
            // Already in place: it becomes the anchor.
            anchorSlot     = original;
            anchorIsPlaced = false;
        } else {
            // Move the row to just before the anchor.
            const qsizetype to = row < anchor ? anchor - 1 : anchor;
            beginMoveRows({}, int(row), int(row), {}, int(anchor));
            items.move(row, to);
            endMoveRows();

            counts.add(original, -1);
            counts.add(anchorSlot, 1);
            placedBefore[anchorSlot] += 1;
            anchorIsPlaced = true;
            row            = to;
        }

        // 4. The same row, maybe with different content.
        const QList<int> roles = changedRoles(std::as_const(items)[row], next[i]);
        if (!roles.isEmpty()) {
            items[row] = next[i];
            emit dataChanged(index(int(row)), index(int(row)), roles);
        }
        --i;
    }

    Q_ASSERT(numberedKeys(items, key) == nextKeys);
}

} // namespace dsqt::model

#endif // DSDIFFLISTMODEL_H
