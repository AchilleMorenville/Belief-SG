#include "Belief-SG/games/leduc_holdem.h"

#include <vector>
#include <iostream>
#include <algorithm>
#include <memory>

#include "Belief-SG/core/action.h"
#include "Belief-SG/core/moves/reveal.h"
#include "Belief-SG/core/moves/set_variable.h"
#include "Belief-SG/core/piece_type.h"
#include "Belief-SG/core/piece_value.h"
#include "Belief-SG/core/play_graph.h"
#include "Belief-SG/core/player_id.h"
#include "Belief-SG/core/point_of_view.h"
#include "Belief-SG/core/position.h"
#include "Belief-SG/core/variable.h"

#include "Belief-SG/core/moves/move_piece.h"
#include "Belief-SG/core/moves/set_next_player.h"
#include "Belief-SG/core/moves/set_next_players.h"

namespace belief_sg {

LeducHoldem::LeducHoldem() {
    std::vector<std::vector<int>> adj(4, std::vector<int>());  // 0: player 1's hand, 1: player 2's hand, 2 : board, 3 : deck
    play_graph_ = PlayGraph(adj);

    card_type_ = std::make_shared<const PieceType>(std::vector<PieceValue>{
        PieceValue({{"rank", 0}}),
        PieceValue({{"rank", 1}}),
        PieceValue({{"rank", 2}})
    });
}

std::string LeducHoldem::name() const {
    return "Leduc Holdem";
}

int LeducHoldem::num_players() const {
    return num_players_;
}

const PlayGraph& LeducHoldem::play_graph() const {
    return play_graph_;
}

State LeducHoldem::initial_state(const PointOfView& point_of_view) const {
    StateBuilder state_builder(this->shared_from_this(), point_of_view);

    state_builder.set_initial_players({kChancePlayerId});

    for (int i = 0; i < 2; i++) {
        state_builder.add_piece(card_type_, PieceValue({{"rank", 0}}), {}, Position(3));
        state_builder.add_piece(card_type_, PieceValue({{"rank", 1}}), {}, Position(3));
        state_builder.add_piece(card_type_, PieceValue({{"rank", 2}}), {}, Position(3));
    }

    state_builder.add_variable({"pot", 2});
    state_builder.add_variable({"players_money", std::vector<int>{-1, -1}});

    state_builder.add_variable({"count_raise", 0});
    state_builder.add_variable({"count_call", 0});
    
    state_builder.add_variable({"round", 0});

    state_builder.add_variable({"folded", kInvalidPlayerId});

    return state_builder.build();
}

std::vector<ProbAction> LeducHoldem::legal_actions(const State& state, PlayerId player_id) const {
    if (std::ranges::find(state.current_players(), player_id) == state.current_players().end()) {
        std::cout << "Player is not current \n";
        return {};
    }

    std::vector<ProbAction> actions;

    if (player_id == kChancePlayerId) {  // Dealing, revealing cards, ending
        int round = state.variable("round").value<int>();
        if (round == 0) {  // First round => deal cards
            std::vector<std::unique_ptr<Move>> moves;
            moves.push_back(std::make_unique<MovePiece>(Position(3), Position(0)));
            moves.push_back(std::make_unique<Reveal>(Position(0), std::vector<PlayerId>{0}));
            moves.push_back(std::make_unique<MovePiece>(Position(3), Position(1)));
            moves.push_back(std::make_unique<Reveal>(Position(1), std::vector<PlayerId>{1}));
            
            moves.push_back(std::make_unique<SetVariable>(Variable("count_raise", 0)));
            moves.push_back(std::make_unique<SetVariable>(Variable("count_call", 0)));

            moves.push_back(std::make_unique<SetNextPlayer>(0));
            actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
        } else if (round == 1) {  // Second round => reveal a single card
            std::vector<std::unique_ptr<Move>> moves;
            moves.push_back(std::make_unique<MovePiece>(Position(3), Position(2)));
            moves.push_back(std::make_unique<Reveal>(Position(2), std::vector<PlayerId>{0, 1}));
            
            moves.push_back(std::make_unique<SetVariable>(Variable("count_raise", 0)));
            moves.push_back(std::make_unique<SetVariable>(Variable("count_call", 0)));

            moves.push_back(std::make_unique<SetNextPlayer>(0));
            actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
        } else if (round == 2) {  // Reveal players cards
            std::vector<std::unique_ptr<Move>> moves;
            moves.push_back(std::make_unique<Reveal>(Position(0), std::vector<PlayerId>{0, 1}));
            moves.push_back(std::make_unique<Reveal>(Position(1), std::vector<PlayerId>{0, 1}));
            moves.push_back(std::make_unique<SetNextPlayers>(std::vector<PlayerId>{}));
            actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
        }
    } else {  // Player
        int round = state.variable("round").value<int>();
        int count_raise = state.variable("count_raise").value<int>();
        int count_call = state.variable("count_call").value<int>();

        std::vector<std::unique_ptr<Move>> call_moves;
        if (count_raise != 0) {
            int pot = state.variable("pot").value<int>();
            std::vector<int> players_money = state.variable("players_money").value<std::vector<int>>();
            pot += (round + 1) * 2;
            players_money[player_id] -= (round + 1) * 2;
            call_moves.push_back(std::make_unique<SetVariable>(Variable("pot", pot)));
            call_moves.push_back(std::make_unique<SetVariable>(Variable("players_money", players_money)));
        }
        if (count_raise == 0 && count_call == 0) {
            call_moves.push_back(std::make_unique<SetNextPlayer>((player_id + 1) % 2));
        } else {
            call_moves.push_back(std::make_unique<SetVariable>(Variable("round", round+1)));
            call_moves.push_back(std::make_unique<SetNextPlayer>(kChancePlayerId));
        }
        call_moves.push_back(std::make_unique<SetVariable>(Variable("count_call", count_call+1)));
        actions.push_back(ProbAction(Action(std::move(call_moves)), 1.0));

        if (count_raise < 2) {
            std::vector<std::unique_ptr<Move>> raise_moves;
            int pot = state.variable("pot").value<int>();
            std::vector<int> players_money = state.variable("players_money").value<std::vector<int>>();
            
            if (count_raise == 0) {
                pot += (round + 1) * 2;
                players_money[player_id] -= (round + 1) * 2;
            } else {
                pot += (round + 1) * 4;
                players_money[player_id] -= (round + 1) * 4;
            }
            raise_moves.push_back(std::make_unique<SetVariable>(Variable("pot", pot)));
            raise_moves.push_back(std::make_unique<SetVariable>(Variable("players_money", players_money)));
            raise_moves.push_back(std::make_unique<SetNextPlayer>((player_id + 1) % 2));
            raise_moves.push_back(std::make_unique<SetVariable>(Variable("count_raise", count_raise+1)));
            actions.push_back(ProbAction(Action(std::move(raise_moves)), 1.0));
        }

        std::vector<std::unique_ptr<Move>> fold_moves;
        fold_moves.push_back(std::make_unique<SetVariable>(Variable("folded", player_id)));
        fold_moves.push_back(std::make_unique<SetNextPlayers>(std::vector<PlayerId>{}));
        actions.push_back(ProbAction(Action(std::move(fold_moves)), 1.0));
    }

    return actions;
}

bool LeducHoldem::is_terminal(const State& state) const {
    return state.current_players().empty();
}

std::vector<double> LeducHoldem::returns(const State& state) const {
    if (!is_terminal(state)) {
        return {0.0, 0.0};
    }

    int folded = state.variable("folded").value<int>();
    int pot = state.variable("pot").value<int>();
    std::vector<int> players_money = state.variable("players_money").value<std::vector<int>>();

    std::vector<double> returns(2, 0.0);
    if (folded != kInvalidPlayerId) {
        returns[folded] = players_money[folded];  // Looser
        returns[(folded + 1) % 2] = players_money[(folded + 1) % 2] + pot;  // Winner
    } else {
        int rank_0 = state.get_piece_at(Position(0)).values[0].get_attribute("rank").value<int>();
        int rank_1 = state.get_piece_at(Position(1)).values[0].get_attribute("rank").value<int>();

        if (rank_0 == rank_1) {
            returns[0] = players_money[0] + static_cast<double>(pot)/2;
            returns[1] = players_money[1] + static_cast<double>(pot)/2;
        } else if (rank_0 > rank_1) {  // Player 0 is winner
            returns[0] = players_money[0] + pot;
            returns[1] = players_money[1];
        } else {  // Player 2 is winner
            returns[0] = players_money[0];
            returns[1] = players_money[1] + pot;
        }
    }
 
    return returns;
}

}
