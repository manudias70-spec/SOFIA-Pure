#pragma once

// SOFI Win3x Chibi Minesweeper engine.
// Pure game logic: no ImGui, ZillaLib, DOSBox Pure, or rendering dependencies.

#include <algorithm>
#include <cstdint>
#include <queue>
#include <ctime>
#include <vector>

namespace SofiMinesweeper
{
enum class Difficulty
{
    Beginner = 0,
    Intermediate,
    Expert
};

enum class GameStatus
{
    Ready = 0,
    Playing,
    Won,
    Lost
};

struct DifficultySettings
{
    int columns;
    int rows;
    int mines;
};

inline DifficultySettings GetDifficultySettings(Difficulty difficulty)
{
    switch (difficulty)
    {
    case Difficulty::Intermediate: return { 16, 16, 40 };
    case Difficulty::Expert:       return { 30, 16, 99 };
    case Difficulty::Beginner:
    default:                       return { 9, 9, 10 };
    }
}

struct Cell
{
    bool mine = false;
    bool revealed = false;
    bool flagged = false;
    bool questioned = false;
    int adjacentMines = 0;
};

class Game
{
public:
    Game() : difficulty_(Difficulty::Beginner), columns_(9), rows_(9), mineCount_(10),
             flagsPlaced_(0), revealedSafeCells_(0), status_(GameStatus::Ready),
             firstRevealDone_(false), explodedIndex_(-1), rngState_(static_cast<std::uint32_t>(std::time(NULL)) ^ 0x9E3779B9u)
    {
        Reset(Difficulty::Beginner);
    }

    void Reset(Difficulty difficulty)
    {
        difficulty_ = difficulty;
        const DifficultySettings settings = GetDifficultySettings(difficulty);
        columns_ = settings.columns;
        rows_ = settings.rows;
        mineCount_ = settings.mines;
        flagsPlaced_ = 0;
        revealedSafeCells_ = 0;
        status_ = GameStatus::Ready;
        firstRevealDone_ = false;
        explodedIndex_ = -1;
        cells_.assign(static_cast<std::size_t>(columns_ * rows_), Cell{});
    }

    bool Reveal(int column, int row)
    {
        if (!InBounds(column, row) || status_ == GameStatus::Won || status_ == GameStatus::Lost)
            return false;

        const int index = Index(column, row);
        Cell& selected = cells_[static_cast<std::size_t>(index)];
        if (selected.revealed || selected.flagged)
            return false;

        if (!firstRevealDone_)
        {
            PlaceMines(index);
            firstRevealDone_ = true;
            status_ = GameStatus::Playing;
        }

        if (selected.mine)
        {
            selected.revealed = true;
            explodedIndex_ = index;
            status_ = GameStatus::Lost;
            RevealAllMines();
            return true;
        }

        const int before = revealedSafeCells_;
        RevealFlood(index);
        if (revealedSafeCells_ != before)
            CheckWin();
        return revealedSafeCells_ != before;
    }

    bool ToggleFlag(int column, int row)
    {
        if (!InBounds(column, row) || status_ == GameStatus::Won || status_ == GameStatus::Lost)
            return false;

        Cell& cell = cells_[static_cast<std::size_t>(Index(column, row))];
        if (cell.revealed)
            return false;

        if (cell.flagged)
        {
            cell.flagged = false;
            --flagsPlaced_;
        }
        else
        {
            cell.flagged = true;
            cell.questioned = false;
            ++flagsPlaced_;
        }
        return true;
    }

    // Chord: reveal the unrevealed neighbors when the number of adjacent
    // flags matches the number shown on an already revealed numbered cell.
    bool Chord(int column, int row)
    {
        if (!InBounds(column, row) || status_ != GameStatus::Playing)
            return false;

        const int index = Index(column, row);
        const Cell& center = cells_[static_cast<std::size_t>(index)];
        if (!center.revealed || center.adjacentMines <= 0)
            return false;

        int adjacentFlags = 0;
        std::vector<int> targets;
        ForEachNeighbor(column, row, [&](int nx, int ny)
        {
            const int ni = Index(nx, ny);
            const Cell& neighbor = cells_[static_cast<std::size_t>(ni)];
            if (neighbor.flagged) ++adjacentFlags;
            else if (!neighbor.revealed) targets.push_back(ni);
        });

        if (adjacentFlags != center.adjacentMines)
            return false;

        bool changed = false;
        for (std::size_t i = 0; i < targets.size() && status_ != GameStatus::Lost; ++i)
        {
            const int target = targets[i];
            Cell& cell = cells_[static_cast<std::size_t>(target)];
            if (cell.mine)
            {
                cell.revealed = true;
                explodedIndex_ = target;
                status_ = GameStatus::Lost;
                RevealAllMines();
                changed = true;
                break;
            }
            const int before = revealedSafeCells_;
            RevealFlood(target);
            changed = changed || revealedSafeCells_ != before;
        }
        if (status_ != GameStatus::Lost)
            CheckWin();
        return changed;
    }

    const Cell* GetCell(int column, int row) const
    {
        return InBounds(column, row) ? &cells_[static_cast<std::size_t>(Index(column, row))] : nullptr;
    }

    const std::vector<Cell>& GetCells() const { return cells_; }
    int GetColumns() const { return columns_; }
    int GetRows() const { return rows_; }
    int GetMineCount() const { return mineCount_; }
    int GetFlagsPlaced() const { return flagsPlaced_; }
    int GetMinesRemaining() const { return mineCount_ - flagsPlaced_; }
    int GetRevealedSafeCells() const { return revealedSafeCells_; }
    int GetExplodedIndex() const { return explodedIndex_; }
    GameStatus GetStatus() const { return status_; }
    Difficulty GetDifficulty() const { return difficulty_; }
    bool IsFirstRevealDone() const { return firstRevealDone_; }

    void RevealAllMines()
    {
        for (std::size_t i = 0; i < cells_.size(); ++i)
            if (cells_[i].mine) cells_[i].revealed = true;
    }

private:
    Difficulty difficulty_;
    int columns_;
    int rows_;
    int mineCount_;
    int flagsPlaced_;
    int revealedSafeCells_;
    GameStatus status_;
    bool firstRevealDone_;
    int explodedIndex_;
    std::vector<Cell> cells_;
    std::uint32_t rngState_;

    std::uint32_t NextRandom()
    {
        // Small xorshift32 PRNG avoids <random> and Windows macro collisions.
        rngState_ ^= rngState_ << 13;
        rngState_ ^= rngState_ >> 17;
        rngState_ ^= rngState_ << 5;
        return rngState_;
    }

    bool InBounds(int column, int row) const
    {
        return column >= 0 && row >= 0 && column < columns_ && row < rows_;
    }

    int Index(int column, int row) const { return row * columns_ + column; }

    template <typename Fn>
    void ForEachNeighbor(int column, int row, Fn fn) const
    {
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                if (dx == 0 && dy == 0) continue;
                const int nx = column + dx;
                const int ny = row + dy;
                if (InBounds(nx, ny)) fn(nx, ny);
            }
    }

    void PlaceMines(int safeIndex)
    {
        std::vector<int> candidates;
        candidates.reserve(cells_.size());
        const int safeColumn = safeIndex % columns_;
        const int safeRow = safeIndex / columns_;

        // Keep the first clicked cell and its surrounding 8 cells mine-free.
        for (int row = 0; row < rows_; ++row)
            for (int column = 0; column < columns_; ++column)
            {
                if (std::abs(column - safeColumn) <= 1 && std::abs(row - safeRow) <= 1)
                    continue;
                candidates.push_back(Index(column, row));
            }

        for (std::size_t i = candidates.size(); i > 1; --i)
        {
            const std::size_t j = static_cast<std::size_t>(NextRandom()) % i;
            std::swap(candidates[i - 1], candidates[j]);
        }
        for (int i = 0; i < mineCount_; ++i)
            cells_[static_cast<std::size_t>(candidates[static_cast<std::size_t>(i)])].mine = true;

        for (int row = 0; row < rows_; ++row)
            for (int column = 0; column < columns_; ++column)
            {
                Cell& cell = cells_[static_cast<std::size_t>(Index(column, row))];
                if (cell.mine) continue;
                ForEachNeighbor(column, row, [&](int nx, int ny)
                {
                    if (cells_[static_cast<std::size_t>(Index(nx, ny))].mine)
                        ++cell.adjacentMines;
                });
            }
    }

    void RevealFlood(int startIndex)
    {
        std::queue<int> pending;
        pending.push(startIndex);

        while (!pending.empty())
        {
            const int index = pending.front();
            pending.pop();
            Cell& cell = cells_[static_cast<std::size_t>(index)];
            if (cell.revealed || cell.flagged || cell.mine)
                continue;

            cell.revealed = true;
            ++revealedSafeCells_;
            if (cell.adjacentMines != 0)
                continue;

            const int column = index % columns_;
            const int row = index / columns_;
            ForEachNeighbor(column, row, [&](int nx, int ny)
            {
                const int neighborIndex = Index(nx, ny);
                const Cell& neighbor = cells_[static_cast<std::size_t>(neighborIndex)];
                if (!neighbor.revealed && !neighbor.flagged && !neighbor.mine)
                    pending.push(neighborIndex);
            });
        }
    }

    void CheckWin()
    {
        const int safeCells = columns_ * rows_ - mineCount_;
        if (revealedSafeCells_ == safeCells)
            status_ = GameStatus::Won;
    }
};
} // namespace SofiMinesweeper
