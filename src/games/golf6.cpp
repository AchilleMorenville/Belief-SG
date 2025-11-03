#include "Belief-SG/games/golf6.h"

#include <memory>
#include <vector>
#include <iostream>

#include "Belief-SG/core/action.h"
#include "Belief-SG/core/moves/move_piece.h"
#include "Belief-SG/core/moves/remove_piece_values.h"
#include "Belief-SG/core/moves/reveal.h"
#include "Belief-SG/core/moves/set_next_player.h"
#include "Belief-SG/core/moves/set_next_players.h"
#include "Belief-SG/core/moves/set_variable.h"
#include "Belief-SG/core/moves/remove_piece.h"

#include "Belief-SG/core/piece_attribute.h"
#include "Belief-SG/core/piece_type.h"
#include "Belief-SG/core/piece_value.h"
#include "Belief-SG/core/player_id.h"
#include "Belief-SG/core/position.h"
#include "Belief-SG/core/variable.h"
#include "Belief-SG/core/play_graph.h"

namespace belief_sg {

Golf6::Golf6(int num_players) : num_players_(num_players) {
    if (num_players_ < 2 || num_players_ > 4) {
        throw std::invalid_argument("Golf6 must be played with 2 to 4 players");
    }

    // Six nodes per player for the board, one node per player for the hand, one node for the deck, one for the discard
    std::vector<std::vector<int>> adj(7*num_players_ + 2);
    play_graph_ = PlayGraph(adj);

    std::vector<PieceValue> card_values;
    for (int rank_i = 1; rank_i <= 13; rank_i++) {
        card_values.push_back(PieceValue({{"rank", rank_i}}));
    }

    card_type_ = std::make_shared<const PieceType>(card_values);
}

std::string Golf6::name() const {
    return "Golf6";
}

int Golf6::num_players() const {
    return num_players_;
}

const PlayGraph& Golf6::play_graph() const {
    return play_graph_;
}

State Golf6::initial_state(const PointOfView& point_of_view) const {
    StateBuilder state_builder(this->shared_from_this(), point_of_view);
    
    state_builder.set_initial_players({kChancePlayerId});

    for (int piece_value_i = 0; piece_value_i < card_type_->size(); piece_value_i++) {
        for (int i = 0; i < 4; i++) {
            state_builder.add_piece(
                card_type_,
                card_type_->value_from_index(piece_value_i),
                {}, 
                Position(7*num_players_ + 1)
            );
        }
    }

    state_builder.add_variable({"dealing", true});
    
    state_builder.add_variable({"revealing", true});
    
    state_builder.add_variable({"drew_from_deck", true});

    return state_builder.build();
}

std::vector<ProbAction> Golf6::legal_actions(const State& state, PlayerId player_id) const {
    if (std::ranges::find(state.current_players(), player_id) == state.current_players().end()) {
        std::cout << "The player can't play in this state\n";
        return {};
    }

    std::vector<ProbAction> actions;

    if (player_id == kChancePlayerId) { // Dealing or removing cards
        bool dealing = state.variable("dealing").value<bool>();
        if (dealing) {
            int remaining = state.get_pieces_at(Position(7*num_players_ + 1)).size();
            int position = 52 - remaining;
            
            std::vector<std::unique_ptr<Move>> moves;
            moves.push_back(std::make_unique<MovePiece>(Position(7*num_players_ + 1), Position(position)));
            if (remaining == 53 - 6*num_players_) { // Dealt to last player
                moves.push_back(std::make_unique<MovePiece>(Position(7*num_players_ + 1), Position(7*num_players_)));
                moves.push_back(std::make_unique<Reveal>(Position(7*num_players_), all_players()));
                moves.push_back(std::make_unique<SetNextPlayer>(0));
                moves.push_back(std::make_unique<SetVariable>(Variable("dealing", false)));
                moves.push_back(std::make_unique<SetVariable>(Variable("revealing", true)));
            }
            actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
        } else {  // Should reveal all cards

            int index = -1;
            for (int i = 0; i < 6*num_players_; i++) {
                const Piece& piece = state.get_piece_at(Position(i));
                if (piece.observers != all_players()) {
                    index = i;
                    break;
                }
            }

            if (index == -1) {
                std::vector<std::unique_ptr<Move>> moves;
                moves.push_back(std::make_unique<SetNextPlayers>(std::vector<PlayerId>{}));
                actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
            } else {
                std::vector<std::unique_ptr<Move>> moves;
                moves.push_back(std::make_unique<Reveal>(Position(index), all_players()));
                actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
            }
        }
    } else {
        bool revealing = state.variable("revealing").value<bool>();
        if (revealing) {
            std::vector<int> hidden_pos;
            for (int i = 0; i < 6; i++) {
                const Piece& piece = state.get_piece_at(Position(6*player_id + i));
                if (piece.observers != all_players()) {
                    hidden_pos.push_back(i);
                }
            }

            for (int pos : hidden_pos) {
                std::vector<std::unique_ptr<Move>> moves;
                moves.push_back(std::make_unique<Reveal>(Position(6*player_id + pos), all_players()));
                if (hidden_pos.size() < 6) {  // If already revealed one, then next player.
                    moves.push_back(std::make_unique<SetNextPlayer>((player_id + 1) % num_players_));
                    if (player_id == num_players_-1) {  // If already revealed one and the last player, then start the game normally.
                        moves.push_back(std::make_unique<SetVariable>(Variable("revealing", false)));
                    }
                }
                actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
            }
        } else {
            // Player's turn to play
            if (state.get_pieces_at(Position(6*num_players_ + player_id)).empty()) {  // Pick from deck or discard
                if (!state.get_pieces_at(Position(7*num_players_)).empty()) {  // Can draw from discard
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<MovePiece>(Position(7*num_players_), Position(6*num_players_ + player_id)));
                    moves.push_back(std::make_unique<Reveal>(Position(6*num_players_ + player_id), all_players()));
                    moves.push_back(std::make_unique<SetVariable>(Variable("drew_from_deck", false)));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                }
                if (!state.get_pieces_at(Position(7*num_players_ + 1)).empty()) {  // Can draw from deck
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<MovePiece>(Position(7*num_players_+1), Position(6*num_players_ + player_id)));
                    moves.push_back(std::make_unique<Reveal>(Position(6*num_players_ + player_id), all_players()));
                    moves.push_back(std::make_unique<SetVariable>(Variable("drew_from_deck", true)));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                }
            } else {  // Already picked
                if (state.variable("drew_from_deck").value<bool>() == true) {  // Drew from deck
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<MovePiece>(Position(6*num_players_ + player_id), Position(7*num_players_)));
                    moves.push_back(std::make_unique<SetNextPlayer>((player_id + 1) % num_players_));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                }

                // Replace any of its 6 cards
                for (int i = 0; i < 6; i++) {

                    // Check if play will end
                    bool will_end = true;
                    for (int j = 0; j < 6; j++) {
                        if (j == i) {
                            continue;
                        }
                        const Piece& piece = state.get_piece_at(Position(6*player_id + j));
                        if (piece.observers != all_players()) {
                            will_end = false;
                        }
                    }

                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<Reveal>(Position(6*player_id + i), all_players()));
                    moves.push_back(std::make_unique<MovePiece>(Position(6*player_id + i), Position(7*num_players_)));
                    moves.push_back(std::make_unique<MovePiece>(Position(6*num_players_ + player_id), Position(6*player_id + i)));
                    if (will_end) {
                        moves.push_back(std::make_unique<SetNextPlayer>(kChancePlayerId));
                    } else {
                        moves.push_back(std::make_unique<SetNextPlayer>((player_id + 1) % num_players_));
                    }
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                }
            }
        }
    }

    return actions;
}

bool Golf6::is_terminal(const State& state) const {
    return state.current_players().empty();
}

std::vector<double> Golf6::returns(const State& state) const {
    if (!is_terminal(state)) {
        return std::vector<double>(num_players_, 0.0);
    }
    
    std::vector<double> scores = std::vector<double>(num_players_, 0.0);

    for (int i = 0; i < num_players_; i++) {
        for (int j = 0; j < 3; j++) {
            int rank_0 = state.get_piece_at(Position(6*i + j)).values[0].get_attribute("rank").value<int>();
            int rank_1 = state.get_piece_at(Position(6*i + j + 3)).values[0].get_attribute("rank").value<int>();

            if (rank_0 != rank_1) {
                scores[i] += rank_to_score(rank_0);
                scores[i] += rank_to_score(rank_1);
            }
        }
    }
    
    return scores;
}

std::vector<PlayerId> Golf6::all_players() const {
    std::vector<PlayerId> players(num_players_);
    std::iota(players.begin(), players.end(), 0);
    return players;
}

int Golf6::rank_to_score(int rank) const {
    if (rank == 2) {
        return -2;
    } else if (rank == 11 || rank == 12) {
        return 10;
    } else if (rank == 12) {
        return 0;
    } else {
        return rank;
    }
}

}  // namespace belief_sg
